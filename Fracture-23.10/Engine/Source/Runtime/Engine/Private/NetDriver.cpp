#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "Engine/Source/Runtime/Engine/Public/NetDriver.h"
#include <tlhelp32.h>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

INIT_POSTLOAD(UNetDriver);

bool Fracture_UsesEngineListen()
{
    return !Native::Engine::GetWorldContextFromWorld || !Native::Engine::CreateNetDriver_Local || !Native::Engine::SetWorld || !Native::Engine::InitListen;
}

/*
* 23.10 replication.
*
* The 23.10 exe is a client build: UNetDriver::ServerReplicateActors was compiled out of TickFlush, and the replication graph
* (UFortReplicationGraph) is gutted. Its InitForNetDriver/InitializeActorsInWorld/AddClientConnection slots are "ret" stubs, so it
* never builds class policies or connection managers; it replicates nothing and crashes on the first actor removal (GetMappingPolicy).
* So no ReplicationDriver is used. This file runs the legacy UE 5.1 loop (BuildConsiderList, then per connection relevancy,
* channel open/close and ReplicateActor) with the engine functions the replay recorder uses (FReplayHelper::ReplicateActor).
* Offsets: Offsets/Engine.h (Native/VFT/Member ::Engine, "Replication").
*/
namespace Replication
{
    using ReplicateActorFn = int64 (*)(UActorChannel*);
    using SetChannelActorFn = void (*)(UActorChannel*, AActor*, uint32);
    using CreateChannelByNameFn = UChannel* (*)(UNetConnection*, const FName*, uint32, int32);
    using FindActorChannelRefFn = UActorChannel* (*)(UNetConnection*, const void*);
    using CallPreReplicationFn = void (*)(AActor*, UNetDriver*);
    using IsNetStartupActorFn = bool (*)(const AActor*);
    using IsNetRelevantForFn = bool (*)(const AActor*, const AActor*, const AActor*, const FVector*);
    using CloseFn = int64 (*)(UChannel*, uint8);
    using IsNetReadyFn = int32 (*)(UNetConnection*, bool);
    using ClientHasInitializedLevelForFn = bool (*)(const UNetConnection*, const AActor*);
    using SendClientAdjustmentFn = void (*)(void*);

    static_assert(sizeof(FVector) == 0x18, "IsNetRelevantFor takes the UE5 double FVector");

    constexpr uint8 CloseReason_Relevancy = 3;
    constexpr uint8 CloseReason_TearOff = 4;
    constexpr uint32 CreateFlags_OpenedLocally = 2;
    constexpr uint8 ChannelFlag_Closing = 0x2;
    constexpr uint8 Connection_Open = 3;
    constexpr double ReceiveTimeout = 1.5; // UE 5.1 PrepConnections: no replication to a connection that sent nothing for 1.5 s
    constexpr int32 InternalFlags_Dead = (1 << 21) | (1 << 28) | (1 << 29); // EInternalObjectFlags Garbage | Unreachable | PendingKill

    struct FFunctions
    {
        ReplicateActorFn ReplicateActor = NativeFn<ReplicateActorFn>(Native::Engine::ActorChannel_ReplicateActor);
        SetChannelActorFn SetChannelActor = NativeFn<SetChannelActorFn>(Native::Engine::ActorChannel_SetChannelActor);
        CreateChannelByNameFn CreateChannelByName = NativeFn<CreateChannelByNameFn>(Native::Engine::Connection_CreateChannelByName);
        FindActorChannelRefFn FindActorChannelRef = NativeFn<FindActorChannelRefFn>(Native::Engine::Connection_FindActorChannelRef);
        CallPreReplicationFn CallPreReplication = NativeFn<CallPreReplicationFn>(Native::Engine::Actor_CallPreReplication);
        IsNetStartupActorFn IsNetStartupActor = NativeFn<IsNetStartupActorFn>(Native::Engine::Actor_IsNetStartupActor);

        bool IsComplete() const
        {
            return ReplicateActor && SetChannelActor && CreateChannelByName && FindActorChannelRef && CallPreReplication && IsNetStartupActor
                && VFT::Engine::Actor_IsNetRelevantFor && VFT::Engine::Channel_Close && VFT::Engine::Connection_IsNetReady && VFT::Engine::Connection_ClientHasInitializedLevelFor
                && Member::Engine::NetDriver_ReplicationFrame && Member::Engine::NetDriver_NetworkObjects && Member::Engine::NetworkObjectList_Active
                && Member::Engine::NetworkObjectInfo_NextUpdateTime && Member::Engine::World_TimeSeconds && Member::Engine::Connection_State && Member::Engine::Channel_Flags;
        }
    };

    struct FActorState
    {
        double LastRelevant = 0.0;
        double LastSent = 0.0;
    };

    struct FConnectionState
    {
        std::unordered_map<uint64, FActorState> Actors; // key: FNetworkObjectInfo::WeakActor (ObjectIndex | SerialNumber << 32)
        double LastReceiveValue = -1.0;
        double LastReceiveChange = 0.0;
    };

    struct FViewer
    {
        AActor* InViewer;
        AActor* ViewTarget;
        FVector Location;
    };

    struct FConsidered
    {
        uint8* Info; // FNetworkObjectInfo*
        AActor* Actor;
        uint64 Key;
        bool bStartup;
    };

    static std::unordered_map<UNetConnection*, FConnectionState> ConnectionStates;
    static std::unordered_set<uint64> BrokenActors; // an engine call faulted on these, they are never touched again
    static int32 BrokenLogCount = 0;

    // Periodic status line
    static double NextStatusTime = 0.0;
    static int32 StatusFrames = 0, StatusSaturatedFrames = 0, StatusOpened = 0, StatusReplicated = 0, StatusClosed = 0, StatusConsidered = 0;

    static double NowSeconds()
    {
        static LARGE_INTEGER Frequency = []() { LARGE_INTEGER F; QueryPerformanceFrequency(&F); return F; }();
        LARGE_INTEGER Counter;
        QueryPerformanceCounter(&Counter);
        return double(Counter.QuadPart) / double(Frequency.QuadPart);
    }

    static double RandomUnit()
    {
        static uint64 State = 0x9E3779B97F4A7C15ull;
        State ^= State << 13;
        State ^= State >> 7;
        State ^= State << 17;
        return double(State >> 11) * (1.0 / 9007199254740992.0);
    }

    template <typename T>
    static T& At(const void* Base, uint32 Offset)
    {
        return *(T*)(uint64(Base) + Offset);
    }

    template <typename Fn>
    static Fn VirtualAt(const void* Object, uint32 Index)
    {
        return (Fn)(*(void***)Object)[Index];
    }

    static bool IsLiveActor(const AActor* Actor)
    {
        if (!Actor)
            return false;

        auto Item = UObject::GObjects->GetItemByIndex(Actor->Index);

        if (!Item || Item->Object != Actor || (Item->Flags & InternalFlags_Dead))
            return false;

        return !Actor->bActorIsBeingDestroyed;
    }

    static bool IsClosing(const UActorChannel* Channel)
    {
        return (At<uint8>(Channel, Member::Engine::Channel_Flags) & ChannelFlag_Closing) != 0;
    }

    // ---- Fault guards. One engine call each, no C++ objects with destructors in them (C2712). Only access violations are caught;
    // a broken actor is then skipped for the rest of the match instead of taking the whole server down.
    static int AccessViolationOnly(unsigned int Code)
    {
        return Code == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
    }

    // Actor and WeakActor are copied while every FNetworkObjectInfo is still alive: an actor destroyed later this frame frees its info.
    struct FSnapshotEntry
    {
        uint8* Info;
        AActor* Actor;
        uint64 Key;
    };

    static int32 GuardedSnapshot(uint8* Set, FSnapshotEntry* Out, int32 Max)
    {
        __try
        {
            // TSet<TSharedPtr<FNetworkObjectInfo>>: TSparseArray data +0x0 / num +0x8, allocation bits inline +0x10 or heap +0x20, stride 0x18
            auto Data = *(uint8**)(Set + 0x0);
            auto Num = *(int32*)(Set + 0x8);
            auto Bits = *(uint32**)(Set + 0x20);

            if (!Bits)
                Bits = (uint32*)(Set + 0x10);

            int32 Count = 0;

            for (int32 i = 0; Data && i < Num && Count < Max; i++)
            {
                if (!(Bits[i >> 5] & (1u << (i & 31))))
                    continue;

                if (auto Info = *(uint8**)(Data + uint64(i) * 0x18))
                    Out[Count++] = { Info, *(AActor**)(Info + 0x0), *(uint64*)(Info + 0x8) };
            }

            return Count;
        }
        __except (AccessViolationOnly(GetExceptionCode()))
        {
            return -1;
        }
    }

    static bool GuardedCallPreReplication(CallPreReplicationFn Fn, AActor* Actor, UNetDriver* Driver)
    {
        __try { Fn(Actor, Driver); return true; }
        __except (AccessViolationOnly(GetExceptionCode())) { return false; }
    }

    static int32 GuardedIsNetRelevantFor(const AActor* Actor, const AActor* InViewer, const AActor* ViewTarget, const FVector* Location)
    {
        __try { return VirtualAt<IsNetRelevantForFn>(Actor, VFT::Engine::Actor_IsNetRelevantFor)(Actor, InViewer, ViewTarget, Location) ? 1 : 0; }
        __except (AccessViolationOnly(GetExceptionCode())) { return -1; }
    }

    static int32 GuardedClientHasInitializedLevelFor(const UNetConnection* Connection, const AActor* Actor)
    {
        __try { return VirtualAt<ClientHasInitializedLevelForFn>(Connection, VFT::Engine::Connection_ClientHasInitializedLevelFor)(Connection, Actor) ? 1 : 0; }
        __except (AccessViolationOnly(GetExceptionCode())) { return -1; }
    }

    static UActorChannel* GuardedOpenChannel(const FFunctions* F, UNetConnection* Connection, const FName* ChannelName, AActor* Actor, bool* bFault)
    {
        __try
        {
            auto Channel = (UActorChannel*)F->CreateChannelByName(Connection, ChannelName, CreateFlags_OpenedLocally, -1);

            if (Channel)
                F->SetChannelActor(Channel, Actor, 0);

            return Channel;
        }
        __except (AccessViolationOnly(GetExceptionCode()))
        {
            *bFault = true;
            return nullptr;
        }
    }

    static bool GuardedReplicateActor(ReplicateActorFn Fn, UActorChannel* Channel)
    {
        __try { Fn(Channel); return true; }
        __except (AccessViolationOnly(GetExceptionCode())) { return false; }
    }

    static bool GuardedClose(UChannel* Channel, uint8 Reason)
    {
        __try { VirtualAt<CloseFn>(Channel, VFT::Engine::Channel_Close)(Channel, Reason); return true; }
        __except (AccessViolationOnly(GetExceptionCode())) { return false; }
    }

    static bool GuardedSendClientAdjustment(void* PredictionInterface)
    {
        __try { VirtualAt<SendClientAdjustmentFn>(PredictionInterface, VFT::Engine::NetworkPrediction_SendClientAdjustment)(PredictionInterface); return true; }
        __except (AccessViolationOnly(GetExceptionCode())) { return false; }
    }

    static void MarkBroken(uint64 Key, AActor* Actor, const char* Where)
    {
        BrokenActors.insert(Key);

        if (BrokenLogCount++ < 50)
            printf("[Replication] Access violation in %s for %s, this actor is no longer replicated\n", Where, Actor && Actor->Class ? Actor->Class->GetName().c_str() : "(unknown)");
    }

    // The driver's channel definition for UActorChannel ("Actor" in the engine config), read from the driver instead of building an FName.
    static bool FindActorChannelName(UNetDriver* Driver, FName& OutName)
    {
        auto ActorChannelClass = UActorChannel::StaticClass();

        for (auto& Definition : Driver->ChannelDefinitions)
        {
            UClass* ChannelClass = Definition.ChannelClass;

            if (ChannelClass && ActorChannelClass && ChannelClass->IsSubclassOf(ActorChannelClass))
            {
                OutName = Definition.ChannelName;
                return true;
            }
        }

        return false;
    }

    // UE 5.1 APlayerController::SendClientAdjustment: movement acks/corrections for the possessed character, at most once per frame.
    static void SendClientAdjustment(APlayerController* PlayerController)
    {
        if (!PlayerController || !VFT::Engine::NetworkPrediction_SendClientAdjustment)
            return;

        auto Pawn = PlayerController->Pawn;

        if (!Pawn || PlayerController->AcknowledgedPawn != Pawn || Pawn->RemoteRole != ENetRole::ROLE_AutonomousProxy || !Pawn->IsA(ACharacter::StaticClass()))
            return;

        auto Movement = ((ACharacter*)Pawn)->CharacterMovement;
        static UClass* PredictionInterfaceClass = INetworkPredictionInterface::StaticClass();

        if (!Movement || !PredictionInterfaceClass)
            return;

        if (auto Interface = Movement->GetInterface(PredictionInterfaceClass))
        {
            if (!GuardedSendClientAdjustment(Interface))
            {
                static bool bLogged = false;

                if (!bLogged)
                    printf("[Replication] Access violation in SendClientAdjustment for %s\n", Pawn->Class->GetName().c_str());

                bLogged = true;
            }
        }
    }

    static bool MakeViewer(UNetConnection* Connection, FViewer& Out)
    {
        auto PlayerController = Connection->PlayerController;
        auto OwningActor = Connection->OwningActor;

        if (!OwningActor)
            return false;

        // UE 5.1 PrepConnections: the player controller's view target, or the owning actor
        AActor* ViewTarget = PlayerController ? PlayerController->GetViewTarget() : nullptr;

        if (!IsLiveActor(ViewTarget))
            ViewTarget = OwningActor;

        Out.InViewer = PlayerController ? (AActor*)PlayerController : OwningActor;
        Out.ViewTarget = ViewTarget;
        Out.Location = ViewTarget->K2_GetActorLocation();
        Connection->ViewTarget = ViewTarget;
        return true;
    }

    // Connection->LastReceiveTime only changes when a packet arrives; stop sending if it has been still for ReceiveTimeout (client hitch / load).
    static bool IsReceiving(UNetConnection* Connection, FConnectionState& State, double Now)
    {
        if (Connection->LastReceiveTime != State.LastReceiveValue)
        {
            State.LastReceiveValue = Connection->LastReceiveTime;
            State.LastReceiveChange = Now;
        }

        return Now - State.LastReceiveChange < ReceiveTimeout;
    }

    static bool IsRelevant(const FConsidered& Entry, const std::vector<FViewer>& Viewers, bool& bFault)
    {
        for (auto& Viewer : Viewers)
        {
            auto Result = GuardedIsNetRelevantFor(Entry.Actor, Viewer.InViewer, Viewer.ViewTarget, &Viewer.Location);

            if (Result < 0)
            {
                bFault = true;
                return false;
            }

            if (Result)
                return true;
        }

        return false;
    }

    static void ReplicateToConnection(const FFunctions& F, UNetDriver* Driver, UNetConnection* Connection, std::vector<FViewer>& Viewers,
                                      std::vector<FConsidered>& Consider, const FName& ChannelName, double Now)
    {
        auto& State = ConnectionStates[Connection];
        auto PlayerController = Connection->PlayerController;
        auto World = Driver->World;

        // 23.10 default netspeed is 10-15 KB/s, far too slow for a full match (see Config.h)
        if (Connection->CurrentNetSpeed < MinClientNetSpeed)
            Connection->CurrentNetSpeed = MinClientNetSpeed;

        SendClientAdjustment(PlayerController);

        for (auto Child : Connection->Children)
        {
            if (Child)
                SendClientAdjustment(Child->PlayerController);
        }

        if (Consider.empty())
            return;

        // Order: the player's own controller, pawn, player state and the game state first, then whatever waited longest (stock prioritizes by time since last update)
        AActor* const Own[] = { PlayerController, PlayerController ? PlayerController->Pawn : nullptr, PlayerController ? PlayerController->PlayerState : nullptr, World ? World->GameState : nullptr };
        std::vector<std::pair<double, FConsidered*>> Order;
        Order.reserve(Consider.size());

        for (auto& Entry : Consider)
        {
            double SortKey = -1.0;

            if (std::find(std::begin(Own), std::end(Own), Entry.Actor) == std::end(Own))
            {
                auto Found = State.Actors.find(Entry.Key);
                SortKey = Found != State.Actors.end() ? Found->second.LastSent : 0.0;
            }

            Order.emplace_back(SortKey, &Entry);
        }

        std::stable_sort(Order.begin(), Order.end(), [](const auto& A, const auto& B) { return A.first < B.first; });

        auto IsNetReady = VirtualAt<IsNetReadyFn>(Connection, VFT::Engine::Connection_IsNetReady);
        bool bSaturated = !IsNetReady(Connection, false);
        int32 NewChannels = 0;

        if (bSaturated)
            StatusSaturatedFrames++;

        for (auto& [SortKey, Entry] : Order)
        {
            auto Actor = Entry->Actor;

            // Something earlier this frame may have destroyed it, and DestroyActor frees its FNetworkObjectInfo: check before touching Info
            if (!IsLiveActor(Actor) || BrokenActors.contains(Entry->Key))
                continue;

            auto& NextUpdateTime = At<double>(Entry->Info, Member::Engine::NetworkObjectInfo_NextUpdateTime);

            // Out of bandwidth: consider the rest again next frame (stock marks them bPendingNetUpdate)
            if (bSaturated)
            {
                NextUpdateTime = 0.0;
                continue;
            }

            if (Actor->bNetTemporary && Connection->SentTemporaries.Num() > 0)
            {
                bool bSent = false;

                for (auto Sent : Connection->SentTemporaries)
                    bSent |= Sent == Actor;

                if (bSent)
                    continue;
            }

            const bool bIsConnectionController = Actor == PlayerController;
            auto Channel = F.FindActorChannelRef(Connection, Entry->Info + 8); // FNetworkObjectInfo::WeakActor

            // Closed this frame or still closing
            if (Channel && (IsClosing(Channel) || Channel->Actor != Actor))
                continue;

            int32 LevelInitialized = bIsConnectionController ? 1 : GuardedClientHasInitializedLevelFor(Connection, Actor);

            if (LevelInitialized < 0)
            {
                MarkBroken(Entry->Key, Actor, "ClientHasInitializedLevelFor");
                continue;
            }

            const bool bTearOff = Actor->bTearOff;

            if (!Channel && (bTearOff || !LevelInitialized))
                continue;

            bool bRelevant = false;

            if (LevelInitialized && !bTearOff)
            {
                bool bFault = false;
                bRelevant = Actor->bAlwaysRelevant || bIsConnectionController || IsRelevant(*Entry, Viewers, bFault);

                if (bFault)
                {
                    MarkBroken(Entry->Key, Actor, "IsNetRelevantFor");
                    continue;
                }
            }

            if (!Channel && !bRelevant)
                continue;

            auto& ActorState = State.Actors[Entry->Key];

            if (bRelevant)
                ActorState.LastRelevant = Now;

            const bool bRecentlyRelevant = bRelevant || (Channel && Now - ActorState.LastRelevant < Driver->RelevantTimeout);

            if (bRecentlyRelevant)
            {
                if (!Channel)
                {
                    if (NewChannels >= MaxNewChannelsPerFrame)
                    {
                        NextUpdateTime = 0.0;
                        continue;
                    }

                    bool bFault = false;
                    Channel = GuardedOpenChannel(&F, Connection, &ChannelName, Actor, &bFault);

                    if (bFault)
                    {
                        MarkBroken(Entry->Key, Actor, "CreateChannel/SetChannelActor");
                        continue;
                    }

                    // No free channel index: the engine logs it, try again later
                    if (!Channel)
                        continue;

                    NewChannels++;
                    StatusOpened++;
                }

                if (!IsClosing(Channel))
                {
                    if (!GuardedReplicateActor(F.ReplicateActor, Channel))
                    {
                        MarkBroken(Entry->Key, Actor, "ReplicateActor");
                        continue;
                    }

                    ActorState.LastSent = Now;
                    StatusReplicated++;
                }

                bSaturated = !IsNetReady(Connection, false);
            }

            // Not relevant for RelevantTimeout, or torn off: close the channel (startup actors keep theirs while their level is loaded)
            if ((!bRecentlyRelevant || bTearOff) && Channel && !IsClosing(Channel) && (!LevelInitialized || !Entry->bStartup))
            {
                if (!GuardedClose(Channel, bTearOff ? CloseReason_TearOff : CloseReason_Relevancy))
                    MarkBroken(Entry->Key, Actor, "Channel Close");
                else
                    StatusClosed++;
            }
        }
    }

    static void ForgetStaleState(UNetDriver* Driver, double Now)
    {
        static double NextPrune = 0.0;

        for (auto It = ConnectionStates.begin(); It != ConnectionStates.end();)
        {
            bool bStillConnected = false;

            for (auto Connection : Driver->ClientConnections)
                bStillConnected |= Connection == It->first;

            It = bStillConnected ? std::next(It) : ConnectionStates.erase(It);
        }

        if (Now < NextPrune)
            return;

        NextPrune = Now + 30.0;

        for (auto& [Connection, State] : ConnectionStates)
        {
            for (auto It = State.Actors.begin(); It != State.Actors.end();)
                It = (Now - (std::max)(It->second.LastRelevant, It->second.LastSent) > 60.0) ? State.Actors.erase(It) : std::next(It);
        }
    }

    static void ServerReplicateActors(UNetDriver* Driver, float DeltaSeconds)
    {
        if (!Driver)
            return;

        // A new connection can reuse a freed connection's address, so drop all per-connection state once nobody is connected
        if (Driver->ClientConnections.Num() <= 0)
        {
            ConnectionStates.clear();
            return;
        }

        static const FFunctions F;
        static bool bDisabled = false;

        if (bDisabled)
            return;

        if (!F.IsComplete())
        {
            printf("[Replication] Replication offsets are not set in Offsets/Engine.h, nothing will replicate\n");
            bDisabled = true;
            return;
        }

        auto World = Driver->World;

        if (!World)
            return;

        static FName ActorChannelName;
        static bool bHaveChannelName = false;

        if (!bHaveChannelName)
        {
            if (!FindActorChannelName(Driver, ActorChannelName))
            {
                static bool bLogged = false;

                if (!bLogged)
                    printf("[Replication] The net driver has no ActorChannel definition yet, waiting\n");

                bLogged = true;
                return;
            }

            bHaveChannelName = true;
            printf("[Replication] Replicating from TickFlush (actor channel '%s')\n", ActorChannelName.ToString().c_str());
        }

        // FRepLayout::UpdateChangelistMgr only compares properties again when this changes, the engine bumps it once per replication frame
        ++At<uint32>(Driver, Member::Engine::NetDriver_ReplicationFrame);

        const double Now = NowSeconds();
        const double WorldTime = At<double>(World, Member::Engine::World_TimeSeconds);

        ForgetStaleState(Driver, Now);

        // ---- Connections that can receive this frame (UE 5.1 ServerReplicateActors_PrepConnections)
        std::vector<std::pair<UNetConnection*, std::vector<FViewer>>> Ready;

        for (auto Connection : Driver->ClientConnections)
        {
            if (!Connection)
                continue;

            auto& State = ConnectionStates[Connection];
            FViewer Viewer;

            if (At<uint8>(Connection, Member::Engine::Connection_State) != Connection_Open || !IsReceiving(Connection, State, Now) || !MakeViewer(Connection, Viewer))
            {
                Connection->ViewTarget = nullptr;

                for (auto Child : Connection->Children)
                {
                    if (Child)
                        Child->ViewTarget = nullptr;
                }

                continue;
            }

            std::vector<FViewer> Viewers{ Viewer };

            for (auto Child : Connection->Children)
            {
                FViewer ChildViewer;

                if (Child && MakeViewer(Child, ChildViewer))
                    Viewers.push_back(ChildViewer);
            }

            Ready.emplace_back(Connection, std::move(Viewers));
        }

        if (Ready.empty())
            return;

        // ---- Consider list (UE 5.1 ServerReplicateActors_BuildConsiderList)
        auto NetworkObjects = At<uint8*>(Driver, Member::Engine::NetDriver_NetworkObjects);

        if (!NetworkObjects)
            return;

        auto ActiveSet = NetworkObjects + Member::Engine::NetworkObjectList_Active;
        const int32 Slots = At<int32>(ActiveSet, 0x8);
        static std::vector<FSnapshotEntry> Snapshot;
        Snapshot.resize(Slots > 0 ? Slots : 0);

        const int32 Count = Slots > 0 ? GuardedSnapshot(ActiveSet, Snapshot.data(), Slots) : 0;

        if (Count < 0)
        {
            static bool bLogged = false;

            if (!bLogged)
                printf("[Replication] The network object list could not be read, replication is paused\n");

            bLogged = true;
            return;
        }

        std::vector<FConsidered> Consider;
        Consider.reserve(Count);

        for (int32 i = 0; i < Count; i++)
        {
            auto [Info, Actor, Key] = Snapshot[i];

            // CallPreReplication of an earlier actor can destroy this one (and free Info): check the actor before touching Info
            if (!IsLiveActor(Actor) || BrokenActors.contains(Key))
                continue;

            if (Actor->RemoteRole == ENetRole::ROLE_None || Actor->NetDriverName.ComparisonIndex != Driver->NetDriverName.ComparisonIndex)
                continue;

            const bool bStartup = F.IsNetStartupActor(Actor);

            // Map actors that start dormant are already on the client; FlushNetDormancy re-adds them when they change
            if (bStartup && Actor->NetDormancy == ENetDormancy::DORM_Initial)
                continue;

            auto& NextUpdateTime = At<double>(Info, Member::Engine::NetworkObjectInfo_NextUpdateTime);

            if (WorldTime <= NextUpdateTime)
                continue;

            const double Frequency = Actor->NetUpdateFrequency > 0.01f ? Actor->NetUpdateFrequency : 0.01;
            NextUpdateTime = WorldTime + RandomUnit() * DeltaSeconds + 1.0 / Frequency;

            if (!GuardedCallPreReplication(F.CallPreReplication, Actor, Driver))
            {
                MarkBroken(Key, Actor, "CallPreReplication");
                continue;
            }

            Consider.push_back({ Info, Actor, Key, bStartup });
        }

        StatusConsidered += int32(Consider.size());
        StatusFrames++;

        for (auto& [Connection, Viewers] : Ready)
            ReplicateToConnection(F, Driver, Connection, Viewers, Consider, ActorChannelName, Now);

        if (bLogReplication && Now >= NextStatusTime)
        {
            if (NextStatusTime != 0.0)
            {
                printf("[Replication] %d client(s), last 10 s: %d frames, %d actors considered, %d replicated, %d channels opened, %d closed, %d frames out of bandwidth\n",
                       int32(Ready.size()), StatusFrames, StatusConsidered, StatusReplicated, StatusOpened, StatusClosed, StatusSaturatedFrames);
            }

            NextStatusTime = Now + 10.0;
            StatusFrames = StatusSaturatedFrames = StatusOpened = StatusReplicated = StatusClosed = StatusConsidered = 0;
        }
    }
}

static void (*TickFlushOG)(UNetDriver*, float);
static void TickFlush(UNetDriver* Driver, float DeltaSeconds)
{
    if (Driver->World && Driver->World->NetDriver == Driver)
    {
        for (auto& Ticker : Tickers)
            Ticker();

        // Stock UNetDriver::TickFlush replicates first, then ticks (flushes) every client connection
        Replication::ServerReplicateActors(Driver, DeltaSeconds);
    }

    return TickFlushOG(Driver, DeltaSeconds);
}

/*
* Fallback frame hook for when Native::Engine::TickFlush is 0: UObject::ProcessEvent is called many times per frame on the game thread,
* so the Tickers run from there, at most once per world frame (UWorld time changes once per UWorld::Tick).
* Replication does not run from here: ProcessEvent also fires mid packet-receive and mid actor-destroy, which the engine's replication
* code never expects.
*/
static DWORD GameThreadId = 0;
static bool bInFallbackTick = false;
static int64 NextFrameCheck = 0;
static int64 FrameCheckInterval = 0;
static double LastWorldTime = -1.0;

static DWORD FindGameThreadId()
{
    // The UE game thread is the process main thread: the oldest thread of the process.
    DWORD Result = 0;
    uint64 Oldest = ~0ull;
    auto Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 Entry{ sizeof(Entry) };

    for (auto bFound = Thread32First(Snapshot, &Entry); bFound; bFound = Thread32Next(Snapshot, &Entry))
    {
        if (Entry.th32OwnerProcessID != GetCurrentProcessId())
            continue;

        auto Thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, Entry.th32ThreadID);

        if (!Thread)
            continue;

        FILETIME Creation, Exit, Kernel, User;

        if (GetThreadTimes(Thread, &Creation, &Exit, &Kernel, &User))
        {
            auto Time = ULARGE_INTEGER{ Creation.dwLowDateTime, Creation.dwHighDateTime }.QuadPart;

            if (Time < Oldest)
            {
                Oldest = Time;
                Result = Entry.th32ThreadID;
            }
        }

        CloseHandle(Thread);
    }

    CloseHandle(Snapshot);
    return Result;
}

static void FallbackTick()
{
    LARGE_INTEGER Now;
    QueryPerformanceCounter(&Now);

    if (Now.QuadPart < NextFrameCheck)
        return;

    NextFrameCheck = Now.QuadPart + FrameCheckInterval;

    auto World = UWorld::GetWorld();

    if (!World || !World->NetDriver)
        return;

    bInFallbackTick = true;

    auto Time = UGameplayStatics::GetTimeSeconds(World);

    if (Time != LastWorldTime)
    {
        LastWorldTime = Time;

        for (auto& Ticker : Tickers)
            Ticker();
    }

    bInFallbackTick = false;
}

static void (*ProcessEventOG)(UObject*, UFunction*, void*);
static void ProcessEvent(UObject* Object, UFunction* Function, void* Params)
{
    ProcessEventOG(Object, Function, Params);

    if (bInit && !bInFallbackTick && GetCurrentThreadId() == GameThreadId)
        FallbackTick();
}

void UNetDriver__PostLoad()
{
    if constexpr (Native::Engine::TickFlush != 0)
    {
        printf("[Fracture] Hooking UNetDriver::TickFlush (Tickers + replication)\n");
        Hook(ImageBase + Native::Engine::TickFlush, TickFlush, TickFlushOG);
    }
    else
    {
        LARGE_INTEGER Frequency;
        QueryPerformanceFrequency(&Frequency);
        FrameCheckInterval = Frequency.QuadPart / 1000;
        GameThreadId = FindGameThreadId();

        auto Target = SDK::Offsets::ProcessEvent ? ImageBase + SDK::Offsets::ProcessEvent : uint64(UObject::GObjects->GetByIndex(0)->VTable[SDK::Offsets::ProcessEventIdx]);

        printf("[Fracture] TickFlush not set for 23.10, running Tickers from ProcessEvent (game thread %lu); nothing replicates in this mode\n", GameThreadId);
        Hook(Target, ProcessEvent, ProcessEventOG);
    }
}
