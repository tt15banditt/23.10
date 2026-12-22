#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "Engine/Source/Runtime/Engine/Public/NetDriver.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortGameModeAthena.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/AthenaAISystem.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/Navigation/AthenaNavSystem.h"
#include "FortniteGame/Source/FortniteAI/Public/Athena/AI/Systems/AthenaAIServicePlayerBots.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/ControllerComponents/FortControllerComponent_TournamentStatsTracker.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortAthenaVehicleSpawner.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortPlayerControllerAthena.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/GameStateComponents/FortGameStateComponent_BattleRoyaleGamePhaseLogic.h"
#include "FortniteGame/Source/FortniteGame/Public/Building/BGAConsumableSpawner.h"
#include "FortniteGame/Source/FortniteGame/Public/Building/BuildingItemCollectorActor.h"
#include "FortniteGame/Source/FortniteGame/Public/FortGameModeZone.h"
#include "FortniteGame/Source/FortniteGame/Public/FortKismetLibrary.h"
#include "FortniteGame/Source/FortniteGame/Public/Quests/FortQuestManager.h"

INIT_MODULE(AFortGameModeAthena);
INIT_POSTLOAD(AFortGameModeAthena);
INIT_TICKER(AFortGameModeAthena);

static TArray<UFortAbilitySet*> AbilitySets;
static bool bSkipWarmup = false;
bool bSkipAircraft = false;
uint8 PauseWarmupMask = 0;

static bool bMatchPhasesStarted = false;
static bool bWorldLootReady = false;
static std::vector<ULevelStreamingDynamic*> StreamedPlaylistLevels;

// 23.10 SDK has no FFastArraySerializer helpers (UE 5.1 MarkItemDirty / MarkArrayDirty)
static void MarkArrayDirty(FFastArraySerializer& Array)
{
    if (++Array.ArrayReplicationKey == -1)
        Array.ArrayReplicationKey++;

    *(int32*)(__int64(&Array) + Member::GameMode::FastArraySerializer_CachedNumItems) = -1;
    *(int32*)(__int64(&Array) + Member::GameMode::FastArraySerializer_CachedNumItems + 4) = -1;
}

static void MarkItemDirty(FFastArraySerializer& Array, FFastArraySerializerItem& Item)
{
    auto& IDCounter = *(int32*)(__int64(&Array) + Member::GameMode::FastArraySerializer_IDCounter);

    if (Item.ReplicationID == -1)
    {
        Item.ReplicationID = ++IDCounter;

        if (IDCounter == -1)
            IDCounter++;
    }

    Item.ReplicationKey++;
    MarkArrayDirty(Array);
}

int GetLateGamePhase(AFortGameStateAthena* GameState)
{
    if (!GameState || !GameState->MapInfo)
        return 0;

    auto& SafeZoneDefinition = GameState->MapInfo->SafeZoneDefinition;
    auto Count = (int)SafeZoneDefinition.Count.Evaluate();
    auto FinalPhase = Count - 1;

    for (int i = 1; i < Count; i++)
    {
        if (SafeZoneDefinition.Radius.Evaluate((float)i) <= 0.f)
        {
            FinalPhase = i;
            break;
        }
    }

    return FinalPhase - 9 + LateGameZone;
}

void PauseWarmup(EGameModePauseWarmupMaskId MaskId)
{
    PauseWarmupMask |= uint8(MaskId);
}

void UnPauseWarmup(EGameModePauseWarmupMaskId MaskId)
{
    auto bWasPaused = PauseWarmupMask != 0;

    PauseWarmupMask &= ~uint8(MaskId);

    auto World = UWorld::GetWorld();
    auto GameState = World ? (AFortGameStateAthena*)World->GameState : nullptr;
    auto GameMode = World ? (AFortGameModeAthena*)World->AuthorityGameMode : nullptr;

    if (bWasPaused && !PauseWarmupMask && GameState && GameMode && GameState->GamePhase == EAthenaGamePhase::Warmup)
    {
        auto Time = (float)UGameplayStatics::GetTimeSeconds(World);

        GameState->WarmupCountdownStartTime = Time;
        GameState->WarmupCountdownEndTime = Time + GameMode->WarmupCountdownDuration;
    }
}

static UFortPlaylistAthena* FindPlaylist()
{
    if (auto Found = FindObject<UFortPlaylistAthena>(Playlist.c_str()))
        return Found;

    return FindObject<UFortPlaylistAthena>(L"/Game/Athena/Playlists/Playlist_DefaultSolo.Playlist_DefaultSolo");
}

static void StreamPlaylistLevel(AFortGameStateAthena* GameState, TSoftObjectPtr<UWorld>& Level, bool bServerOnly)
{
    static auto StartStreamingAdditionalPlaylistLevel = NativeFn<void (*)(AFortGameStateAthena*, FName, bool)>(Native::GameMode::StartStreamingAdditionalPlaylistLevel);

    auto PackageName = Level.ObjectID.AssetPath.PackageName;

    if (PackageName.IsNone())
        return;

    if (StartStreamingAdditionalPlaylistLevel)
        return StartStreamingAdditionalPlaylistLevel(GameState, PackageName, bServerOnly);

    // 23.10 fallback: stream the level ourselves and replicate its name so clients load it too
    bool bSuccess = false;
    auto StreamingLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(UWorld::GetWorld(), Level, FVector{}, FRotator{}, &bSuccess, FString(), nullptr, false);

    if (!bSuccess || !StreamingLevel)
    {
        printf("[GameMode] Failed to stream playlist level %s\n", PackageName.ToString().c_str());
        return;
    }

    StreamedPlaylistLevels.push_back(StreamingLevel);

    FAdditionalLevelStreamed LevelStreamed{};
    LevelStreamed.LevelName = PackageName;
    LevelStreamed.bIsServerOnly = bServerOnly;

    GameState->AdditionalPlaylistLevelsStreamed.Add(LevelStreamed);
    GameState->OnRep_AdditionalPlaylistLevelsStreamed();
}

static bool AllPlaylistLevelsStreamed()
{
    for (auto StreamingLevel : StreamedPlaylistLevels)
    {
        if (StreamingLevel && !StreamingLevel->IsLevelVisible())
            return false;
    }

    return true;
}

static bool SetupNetDriver(UWorld* World)
{
    static auto GetWorldContextFromWorld = NativeFn<void* (*)(UEngine*, UWorld*)>(Native::Engine::GetWorldContextFromWorld);
    static auto CreateNetDriver_Local = NativeFn<UNetDriver* (*)(UEngine*, void*, FName, FName)>(Native::Engine::CreateNetDriver_Local);
    static auto SetWorld = NativeFn<void (*)(UNetDriver*, UWorld*)>(Native::Engine::SetWorld);
    static auto InitListen = NativeFn<bool (*)(UNetDriver*, UWorld*, FURL*, bool, FString&)>(Native::Engine::InitListen);

    // 23.10: the engine listens on its own (map opened with ?listen) until the natives are found
    if (Fracture_UsesEngineListen() || World->NetDriver || !GetWorldContextFromWorld || !CreateNetDriver_Local || !SetWorld || !InitListen)
        return false;

    auto Engine = UEngine::GetEngine();
    auto NetDriverName = FName(L"GameNetDriver");

    auto WorldContext = GetWorldContextFromWorld(Engine, World);
    if (!WorldContext)
    {
        printf("[GameMode] SetupNetDriver: no world context for the world\n");
        return false;
    }

    // 23.10 argument order: (Engine, Context, NetDriverDefinition, NetDriverName)
    auto NetDriver = World->NetDriver = CreateNetDriver_Local(Engine, WorldContext, NetDriverName, NetDriverName);

    if (!NetDriver)
    {
        printf("[GameMode] SetupNetDriver: CreateNetDriver_Local returned null\n");
        return false;
    }

    NetDriver->NetServerMaxTickRate = 30;
    NetDriver->NetDriverName = NetDriverName;
    NetDriver->World = World;

    if constexpr (Member::Engine::NetDriver_Flag811 != 0)
        *(bool*)(__int64(NetDriver) + Member::Engine::NetDriver_Flag811) = true;

    for (auto& LevelCollection : World->LevelCollections)
        LevelCollection.NetDriver = NetDriver;

    FURL URL{};
    URL.Port = Port;

    FString Error;

    SetWorld(NetDriver, World);

    // No ReplicationDriver on purpose: InitListen logs "ReplicationDriverClass is null! Not using ReplicationDriver.", which is expected.
    // 23.10's UFortReplicationGraph is gutted (init slots are "ret" stubs) and crashed in GetMappingPolicy on the first actor removal.
    // Replication runs from the TickFlush hook in NetDriver.cpp instead.
    NetDriver->ReplicationDriverClass = nullptr;

    // InitListen stores its Notify argument; the second SetWorld puts back the real FNetworkNotify (World+0x28).
    if (!InitListen(NetDriver, World, &URL, false, Error))
    {
        printf("[GameMode] InitListen failed on port %d: %ls\n", Port, Error.CStr() ? Error.CStr() : L"(no error text)");
        return false;
    }

    // Safety net: if the engine still made one (CreateReplicationDriverDelegate), drop it before SetWorld/actor removal can call into it.
    if (NetDriver->ReplicationDriver)
    {
        printf("[GameMode] InitListen created a %s anyway, it is not used on 23.10 and was removed\n", NetDriver->ReplicationDriver->Class->GetName().c_str());
        NetDriver->ReplicationDriver = nullptr;
    }

    SetWorld(NetDriver, World);

    printf("[GameMode] Listening on port %d (replication: Fracture TickFlush loop)\n", Port);
    return true;
}

static int32 GetMaxPlayers(UFortPlaylistAthena* Playlist)
{
    int32 MaxPlayers = Playlist ? Playlist->MaxPlayers : 100;

    if (MaxPlayers < 100)
        MaxPlayers = 100;

    if (MaxPlayers < 1 + MaxPlayerBots)
        MaxPlayers = 1 + MaxPlayerBots;

    return MaxPlayers;
}

static void InjectPlayerBotsService(AFortGameModeAthena* GameMode, UWorld* World, UAthenaAISettings* AISettings)
{
    static auto SetAISettings = NativeFn<void (*)(AFortGameModeAthena*, UAthenaAISettings*)>(Native::GameMode::SetAISettings);

    if (!AISettings)
        return;

    auto& AIServices = AISettings->AIServices;
    auto ServiceBaseClass = UAthenaAIService::StaticClass();
    auto PlayerBotsClass = UAthenaAIServicePlayerBots::StaticClass();

    // 23.10: the game's own UAthenaAIServiceManager setup (InitializeServices -> CreateService) constructs every entry
    // and crashes on a null or non-UAthenaAIService class (read of UClass+0xD4), so drop those before it runs.
    for (int32 i = AIServices.Num() - 1; i >= 0; i--)
    {
        auto ServiceClass = (UClass*)AIServices.Data[i];

        if (ServiceClass && ServiceBaseClass && ServiceClass->IsSubclassOf(ServiceBaseClass))
            continue;

        printf("[GameMode] AISettings %s: removed invalid AI service entry %d (%p)\n", AISettings->GetName().c_str(), i, ServiceClass);
        AIServices.Data[i] = AIServices.Data[AIServices.Num() - 1];
        AIServices.NumElements--;
    }

    if (bEnableAis)
    {
        bool bHasPlayerBotsService = false;

        for (int32 i = 0; i < AIServices.Num(); i++)
        {
            if (auto ServiceClass = (UClass*)AIServices.Data[i]; PlayerBotsClass && ServiceClass->IsSubclassOf(PlayerBotsClass))
                bHasPlayerBotsService = true;
        }

        if (!PlayerBotsClass)
            printf("[GameMode] UAthenaAIServicePlayerBots class not found, bots cannot be added to %s\n", AISettings->GetName().c_str());
        else if (!bHasPlayerBotsService)
            AIServices.Add(PlayerBotsClass);
    }

    for (int32 i = 0; i < AIServices.Num(); i++)
        printf("[GameMode] AI service %d: %s\n", i, ((UClass*)AIServices.Data[i])->GetName().c_str());

    auto AISystem = World->AISystem;

    if (AISystem && AISystem->IsA(UAthenaAISystem::StaticClass()))
        CreateSubsystems((UAthenaAISystem*)AISystem, GameMode);

    if (SetAISettings)
        SetAISettings(GameMode, AISettings);
    else
        GameMode->AISettings = AISettings;
}

// 23.10 fallback for InitializeFlightPath: one straight flight through the drop zone
static void BuildDefaultFlightPath(AFortAthenaMapInfo* MapInfo)
{
    if (!MapInfo || MapInfo->FlightInfos.Num() > 0)
        return;

    auto& DropZone = MapInfo->AircraftDropZone;
    auto& SpawnZone = MapInfo->AircraftSpawnZone;
    auto MapCenter = MapInfo->GetMapCenter();

    double CenterX = DropZone.bIsValid ? (DropZone.Min.X + DropZone.Max.X) / 2. : MapCenter.X;
    double CenterY = DropZone.bIsValid ? (DropZone.Min.Y + DropZone.Max.Y) / 2. : MapCenter.Y;
    double DropHalfSize = DropZone.bIsValid ? (std::min)(DropZone.Max.X - DropZone.Min.X, DropZone.Max.Y - DropZone.Min.Y) / 2. : 100000.;
    double HalfLength = SpawnZone.bIsValid ? (std::min)(SpawnZone.Max.X - SpawnZone.Min.X, SpawnZone.Max.Y - SpawnZone.Min.Y) / 2. : DropHalfSize * 1.5;

    if (HalfLength < DropHalfSize)
        HalfLength = DropHalfSize;

    auto Height = MapInfo->AircraftHeight.Evaluate();
    auto Speed = MapInfo->AircraftSpeed.Evaluate();

    if (Height <= 0.f)
        Height = 17500.f;

    if (Speed <= 0.f)
        Speed = 3000.f;

    auto Yaw = (double)(rand() % 360);
    auto CosYaw = UKismetMathLibrary::DegCos(Yaw);
    auto SinYaw = UKismetMathLibrary::DegSin(Yaw);

    FAircraftFlightInfo FlightInfo{};
    FlightInfo.FlightStartLocation.X = CenterX - CosYaw * HalfLength;
    FlightInfo.FlightStartLocation.Y = CenterY - SinYaw * HalfLength;
    FlightInfo.FlightStartLocation.Z = Height;
    FlightInfo.FlightStartRotation.Yaw = Yaw;
    FlightInfo.FlightSpeed = Speed;
    FlightInfo.TimeTillDropStart = (float)((HalfLength - DropHalfSize) / Speed);
    FlightInfo.TimeTillDropEnd = (float)((HalfLength + DropHalfSize) / Speed);
    FlightInfo.TimeTillFlightEnd = (float)((HalfLength * 2.) / Speed);

    MapInfo->FlightInfos.Add(FlightInfo);
}

static void InitializeMapAndFlight(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState)
{
    static auto InitializeFlightPath = NativeFn<void (*)(AFortAthenaMapInfo*, AFortGameStateAthena*, AFortGameModeAthena*, bool, double, float, float)>(Native::GameMode::InitializeFlightPath);

    InitializeSafeZoneLocations(GameState);

    if (InitializeFlightPath)
        return InitializeFlightPath(GameState->MapInfo, GameState, GameMode, false, 0.f, 0.f, 360.f);

    BuildDefaultFlightPath(GameState->MapInfo);

    if (GameState->MapInfo->FlightInfos.Num() > 0 && GameState->TeamFlightPaths.Num() == 0)
    {
        GameState->TeamFlightPaths.Add(GameState->MapInfo->FlightInfos[0]);
        GameState->FlightPathMidLine = GameState->MapInfo->FlightInfos[0];
    }
}

static void SetupLateGameBus(AFortGameStateAthena* GameState)
{
    if (!bLateGame || !GameState->MapInfo || GameState->MapInfo->FlightInfos.Num() <= 0)
        return;

    auto& FlightInfo = GameState->MapInfo->FlightInfos[0];
    auto BusPhase = GetLateGamePhase(GameState) - 1;

    if (BusPhase < 0 || BusPhase >= SafeZoneLocations.Num())
        return;

    auto& Center = SafeZoneLocations[BusPhase];
    auto Radius = GameState->MapInfo->SafeZoneDefinition.Radius.Evaluate((float)BusPhase);

    if (bLateGameMovingBus && Radius > 0.f)
    {
        auto Speed = FlightInfo.FlightSpeed > 0.f && Radius / 10.f > FlightInfo.FlightSpeed ? FlightInfo.FlightSpeed : Radius / 10.f;
        auto Yaw = FlightInfo.FlightStartRotation.Yaw;

        FlightInfo.FlightStartLocation.X = Center.X - UKismetMathLibrary::DegCos(Yaw) * Speed * 5.f;
        FlightInfo.FlightStartLocation.Y = Center.Y - UKismetMathLibrary::DegSin(Yaw) * Speed * 5.f;
        FlightInfo.FlightStartLocation.Z = 17500.;
        FlightInfo.FlightSpeed = Speed;
        FlightInfo.TimeTillFlightEnd = 10.f;
        FlightInfo.TimeTillDropEnd = 10.f;
    }
    else
    {
        FlightInfo.FlightStartLocation.X = Center.X;
        FlightInfo.FlightStartLocation.Y = Center.Y;
        FlightInfo.FlightStartLocation.Z = 17500.;
        FlightInfo.FlightSpeed = 0.f;
        FlightInfo.TimeTillFlightEnd = 7.f;
        FlightInfo.TimeTillDropEnd = 7.f;
    }

    FlightInfo.TimeTillDropStart = 0.f;

    if (GameState->TeamFlightPaths.Num() > 0)
        GameState->TeamFlightPaths[0] = FlightInfo;

    if (GameState->TeamFlightPaths.Num() == 1)
        GameState->FlightPathMidLine = FlightInfo;
}

static void AddAbilitySet(UFortAbilitySet* Set)
{
    if (Set)
        AbilitySets.Add(Set);
}

static void SetupWorldLoot(AFortGameModeAthena* GameMode);

static void (*ReadyToStartMatchOG)(UObject*, FFrame&, bool*);
static void ReadyToStartMatch(UObject* Context, FFrame& Stack, bool* Ret)
{
    static auto InitializePoiManager = NativeFn<void (*)(AFortPoiManager*)>(Native::GameMode::InitializePoiManager);
    static auto UpdateCullDistanceServer = NativeFn<void (*)(ABuildingActor*)>(Native::GameMode::UpdateCullDistanceServer);
    static auto InitializeMapInfo = NativeFn<AFortAthenaMapInfo* (*)(AFortGameModeAthena*, AFortGameStateAthena*)>(Native::GameMode::InitializeMapInfo);

    Stack.IncrementCode();

    if (Context->IsA(AFortGameModeFrontEnd::StaticClass()))
    {
        *Ret = callOGWithRet(((AGameMode*)Context), Stack.CurrentNativeFunction, ReadyToStartMatch);
        return;
    }

    auto GameMode = (AFortGameModeAthena*)Context;
    auto GameState = (AFortGameStateAthena*)GameMode->GameState;

    if (!MissedSelfSpawns.empty() && GameState->bPlaylistDataIsLoaded)
        ReplayMissedSelfSpawns();

    if (GameMode->WarmupRequiredPlayerCount != 1)
    {
        auto World = UWorld::GetWorld();

        GameMode->bEnableReplicationGraph = true;

        SetupNetDriver(World);

        GameMode->WarmupRequiredPlayerCount = 1;

        auto Playlist = FindPlaylist();

        if (Playlist)
        {
            Playlist->GarbageCollectionFrequency = 9999999999999999.f;
            GameMode->PlaylistHotfixOriginalGCFrequency = 9999999999999999.f;
            GameMode->bDisableGCOnServerDuringMatch = true;
            GameMode->bPlaylistHotfixChangedGCDisabling = true;

            bForceRespawns = bForceRespawns && Playlist->RespawnType == EAthenaRespawnType::None;

            if (bForceRespawns)
            {
                Playlist->RespawnType = bStormRespawns ? EAthenaRespawnType::InfiniteRespawn : EAthenaRespawnType::InfiniteRespawnExceptStorm;
                Playlist->bRespawnInAir = true;
                Playlist->RespawnHeight.Value = 20000.f;
                Playlist->RespawnHeight.Curve.CurveTable = nullptr;
                Playlist->RespawnHeight.Curve.RowName = FName();
                Playlist->RespawnTime.Value = 3.f;
                Playlist->RespawnTime.Curve.CurveTable = nullptr;
                Playlist->RespawnTime.Curve.RowName = FName();
                Playlist->bAllowJoinInProgress = true;
            }

            // 1 human + MaxPlayerBots must fit in the playlist and the session
            if (Playlist->MaxPlayers < 1 + MaxPlayerBots)
                Playlist->MaxPlayers = 1 + MaxPlayerBots;

            InjectPlayerBotsService(GameMode, World, Playlist->AISettings.Get());

            GameState->CurrentPlaylistInfo.BasePlaylist = Playlist;
            GameState->CurrentPlaylistInfo.PlaylistReplicationKey++;
            MarkArrayDirty(GameState->CurrentPlaylistInfo);
            GameState->OnRep_CurrentPlaylistInfo();

            GameMode->CurrentPlaylistId = Playlist->PlaylistId;
            GameState->CurrentPlaylistId = Playlist->PlaylistId;
            GameMode->CurrentPlaylistName = Playlist->PlaylistName;

            if (GameMode->GameSession)
                GameMode->GameSession->MaxPlayers = GetMaxPlayers(Playlist);

            auto StreamingPlaylist = GameState->CurrentPlaylistInfo.OverridePlaylist ? GameState->CurrentPlaylistInfo.OverridePlaylist : GameState->CurrentPlaylistInfo.BasePlaylist;

            for (auto& AdditionalLevel : StreamingPlaylist->AdditionalLevels)
                StreamPlaylistLevel(GameState, AdditionalLevel, false);

            for (auto& AdditionalLevel : StreamingPlaylist->AdditionalLevelsServerOnly)
                StreamPlaylistLevel(GameState, AdditionalLevel, true);

            if (StreamingPlaylist->SharedAssetGroup)
            {
                for (auto& SharedAsset : StreamingPlaylist->SharedAssetGroup->SharedAssetsToLoad)
                {
                    if (!SharedAsset)
                        continue;

                    for (auto& AdditionalLevel : SharedAsset->SharedAdditionalLevels)
                        StreamPlaylistLevel(GameState, AdditionalLevel, false);
                }
            }
        }
        else
        {
            GameState->CurrentPlaylistId = GameMode->CurrentPlaylistId = 0;

            if (GameMode->GameSession)
                GameMode->GameSession->MaxPlayers = GetMaxPlayers(nullptr);
        }

        if (auto MeshNetworkSubsystem = (UMeshNetworkSubsystem*)USubsystemBlueprintLibrary::GetGameInstanceSubsystem(World, UMeshNetworkSubsystem::StaticClass()))
            MeshNetworkSubsystem->NodeType = EMeshNetworkNodeType::Edge;

        if (!GameMode->AIDirector)
        {
            GameMode->AIDirector = SpawnActor<AFortAIDirector>(AAthenaAIDirector::StaticClass(), FVector{}, {}, GameMode);

            if (GameMode->AIDirector)
                GameMode->AIDirector->Activate();
        }

        if (!GameMode->AIGoalManager)
            GameMode->AIGoalManager = SpawnActor<AFortAIGoalManager>(AFortAIGoalManager::StaticClass(), FVector{}, {}, GameMode);

        if (!GameMode->SpawningPolicyManager)
        {
            GameMode->SpawningPolicyManager = SpawnActor<AFortAthenaSpawningPolicyManager>(AFortAthenaSpawningPolicyManager::StaticClass(), FVector{});

            if (GameMode->SpawningPolicyManager)
            {
                GameMode->SpawningPolicyManager->GameStateAthena = GameState;
                GameMode->SpawningPolicyManager->GameModeAthena = GameMode;
            }
        }

        if (auto PoiManager = GameState->PoiManager; PoiManager && !PoiManager->bHasInitalized && InitializePoiManager)
            InitializePoiManager(PoiManager);

        if (World->NetDriver && GameState->HasBegunPlay() && UpdateCullDistanceServer)
        {
            TArray<ABuildingActor*> BuildingActors;
            GetAll<ABuildingActor>(BuildingActors);

            for (auto& BuildingActor : BuildingActors)
            {
                if (BuildingActor && !BuildingActor->bAlwaysUseNetCullDistanceSquaredForRelevancy)
                    UpdateCullDistanceServer(BuildingActor);
            }

            BuildingActors.Free();
        }

        *Ret = false;
        return;
    }

    if (!GameMode->bWorldIsReady)
    {
        TArray<APlayerStart*> Starts;
        GetAll<APlayerStart>(Starts);
        auto StartsNum = Starts.Num();
        Starts.Free();

        if (StartsNum == 0 || !bInit)
        {
            *Ret = false;
            return;
        }

        if (!GameState->MapInfo)
        {
            TArray<AFortAthenaMapInfo*> AllMapInfos;
            GetAll<AFortAthenaMapInfo>(AllMapInfos);
            auto FirstMapInfo = AllMapInfos.Num() > 0 ? AllMapInfos[0] : nullptr;
            AllMapInfos.Free();

            if (FirstMapInfo)
            {
                if (InitializeMapInfo)
                    InitializeMapInfo(GameMode, GameState);
                else
                {
                    GameState->MapInfo = FirstMapInfo;
                    GameState->OnRep_MapInfo();
                }

                if (!GameState->MapInfo)
                {
                    *Ret = false;
                    return;
                }
            }
        }

        if (GameState->MapInfo && GameState->MapInfo->AircraftDropVolume && !GameState->bPlaylistDataIsLoaded)
        {
            *Ret = false;
            return;
        }

        if (GameState->MapInfo)
            InitializeMapAndFlight(GameMode, GameState);

        auto Playlist = GameState->CurrentPlaylistInfo.BasePlaylist;

        if (Playlist)
        {
            bSkipWarmup = Playlist->bSkipWarmup;
            bSkipAircraft = Playlist->bSkipAircraft;
        }

        bLateGame = bLateGame && Playlist && (Playlist->RespawnType == EAthenaRespawnType::None || bForceRespawns) && !bSkipAircraft && GameState->MapInfo && LateGameZone >= 1 && GetLateGamePhase(GameState) >= 1 &&
                    GetLateGamePhase(GameState) < (int)GameState->MapInfo->SafeZoneDefinition.Count.Evaluate();

        SetupLateGameBus(GameState);

        AddAbilitySet(FindObject<UFortAbilitySet>(L"/Game/Abilities/Player/Generic/Traits/DefaultPlayer/GAS_AthenaPlayer.GAS_AthenaPlayer"));

        auto TacticalSprintAbility = FindObject<UFortAbilitySet>(L"/TacticalSprintGame/Gameplay/AS_TacticalSprint.AS_TacticalSprint");

        if (!TacticalSprintAbility)
            TacticalSprintAbility = FindObject<UFortAbilitySet>(L"/TacticalSprint/Gameplay/AS_TacticalSprint.AS_TacticalSprint");

        AddAbilitySet(TacticalSprintAbility);
        AddAbilitySet(FindObject<UFortAbilitySet>(L"/Ascender/Gameplay/Ascender/AS_Ascender.AS_Ascender"));
        AddAbilitySet(FindObject<UFortAbilitySet>(L"/DoorBashContent/Gameplay/AS_DoorBash.AS_DoorBash"));
        AddAbilitySet(FindObject<UFortAbilitySet>(L"/HillScramble/Gameplay/AS_HillScramble.AS_HillScramble"));
        AddAbilitySet(FindObject<UFortAbilitySet>(L"/SlideImpulse/Gameplay/AS_SlideImpulse.AS_SlideImpulse"));

        if (Playlist)
        {
            for (auto& ModifierPtr : Playlist->ModifierList)
            {
                auto Modifier = ModifierPtr.Get();

                if (!Modifier)
                    continue;

                for (auto& DeliveryInfo : Modifier->PersistentAbilitySets)
                {
                    if (!DeliveryInfo.DeliveryRequirements.bApplyToPlayerPawns)
                        continue;

                    for (auto& AbilitySetPtr : DeliveryInfo.AbilitySets)
                        AddAbilitySet(AbilitySetPtr.Get());
                }
            }
        }

        for (auto& Set : AbilitySets)
            Set->AddToRoot();

        GameState->DefaultParachuteDeployTraceForGroundDistance = 10000;

        if (auto GrindRailGameData = FindObject<UCurveTable>(L"/GrindRail/DataTables/GrindRailGameData.GrindRailGameData"))
        {
            static FName UseGrindingMME = FName(L"Default.GrindRails.UseGrindingMME");

            for (auto& Pair : GetRowMap(GrindRailGameData))
            {
                auto Row = (FSimpleCurve*)Pair.Value();

                if (Pair.Key() != UseGrindingMME || !Row)
                    continue;

                for (auto& Key : Row->Keys)
                    Key.Value = 0.f;
            }
        }

        if (GameState->MapInfo)
        {
            auto& VendingMachineRarityCount = GameState->MapInfo->VendingMachineRarityCount;

            for (int i = 0; i < 6; i++)
            {
                float RarityWeight = 0.f;
                UDataTableFunctionLibrary::EvaluateCurveTableRow(VendingMachineRarityCount.Curve.CurveTable, VendingMachineRarityCount.Curve.RowName, (float)i, nullptr, &RarityWeight, FString());

                VendingRarityWeights[i] = RarityWeight;
                VendingRarityWeightSum += RarityWeight;
            }

            UDataTableFunctionLibrary::EvaluateCurveTableRow(VendingMachineRarityCount.Curve.CurveTable, VendingMachineRarityCount.Curve.RowName, 0.f, nullptr, &VendingRarityZeroWeight, FString());

            VendingTotalWeight = 0.0f;

            for (auto& [Rarity, RarityWeight] : VendingRarityWeights)
                VendingTotalWeight += RarityWeight;
        }

        GameMode->DefaultPawnClass = FindObject<UClass>(L"/Game/Athena/PlayerPawn_Athena.PlayerPawn_Athena_C");

        for (auto& Pair : GameState->AllPlayerBuildableClassesIndexLookup)
            BuildingClassMap[Pair.Value()] = (UClass*)Pair.Key();

        // 23.10: no FinishWorldInitialization hook yet, so the loot tables are set up here
        if constexpr (Native::GameMode::FinishWorldInitialization == 0)
            SetupWorldLoot(GameMode);

        bReady = true;
        SetConsoleTitleA("Fracture 23.10 | Joinable");
        GameMode->bWorldIsReady = true;
    }

    int ReadyPlayers = 0;
    TArray<AFortPlayerControllerAthena*> PlayerList;
    GetAll<AFortPlayerControllerAthena>(PlayerList);

    for (auto& PlayerController : PlayerList)
    {
        if (PlayerController->PlayerState && !PlayerController->PlayerState->bIsSpectator && PlayerController->bReadyToStartMatch)
            ReadyPlayers++;
    }

    PlayerList.Free();

    auto VolumeManager = GameState->VolumeManager;
    bool bAllLevelsFinishedStreaming = AllPlaylistLevelsStreamed();

    static auto WaitingToStart = FName(L"WaitingToStart");
    *Ret = GameMode->bWorldIsReady && GameState->bPlaylistDataIsLoaded && GameMode->MatchState == WaitingToStart && bAllLevelsFinishedStreaming && (!VolumeManager || !VolumeManager->bInSpawningStartup) &&
           ReadyPlayers >= GameMode->WarmupRequiredPlayerCount && (bNavCacheAttached || bNavCacheDone || !bBotsWaitForNavmesh);
}

static void SpawnDefaultPawnFor(UObject* Context, FFrame& Stack, APawn** Ret)
{
    AController* NewPlayer;
    AActor* StartSpot;
    Stack.StepCompiledIn(&NewPlayer);
    Stack.StepCompiledIn(&StartSpot);
    Stack.IncrementCode();

    auto GameMode = (AFortGameModeAthena*)Context;

    if (!NewPlayer || (!NewPlayer->IsA(AFortPlayerControllerAthena::StaticClass()) && (!NewPlayer->PlayerState || !NewPlayer->PlayerState->bIsABot)) || !StartSpot)
        return;

    auto PawnClass = GameMode->GetDefaultPawnClassForController(NewPlayer);

    if (!PawnClass)
        return;

    auto Pawn = (APawn*)SpawnActor(PawnClass, StartSpot->GetTransform(), NewPlayer, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);

    for (int Attempt = 0; !Pawn && Attempt < 64; Attempt++)
    {
        auto PlayerStart = GameMode->ChoosePlayerStart(NewPlayer);

        if (PlayerStart)
            Pawn = (APawn*)SpawnActor(PawnClass, PlayerStart->GetTransform(), NewPlayer, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
    }

    if (!Pawn)
        Pawn = (APawn*)SpawnActor(PawnClass, StartSpot->GetTransform(), NewPlayer, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

    *Ret = Pawn;

    if (!Pawn || !NewPlayer->IsA(AFortPlayerControllerAthena::StaticClass()))
        return;

    auto PlayerController = (AFortPlayerControllerAthena*)NewPlayer;
    auto WorldInventory = PlayerController->WorldInventory;
    auto Num = WorldInventory ? WorldInventory->Inventory.ReplicatedEntries.Num() : 0;

    if (Num == 0)
    {
        auto PlayerState = (AFortPlayerStateAthena*)PlayerController->PlayerState;

        RegisterWithQuestManager(PlayerController);

        if (PlayerController->XPComponent)
        {
            PlayerState->SeasonLevelUIDisplay = PlayerController->XPComponent->CurrentLevel;
            PlayerState->OnRep_SeasonLevelUIDisplay();
        }
    }
}

static void (*HandleStartingNewPlayerOG)(UObject*, FFrame&, void*);
static void HandleStartingNewPlayer(UObject* Context, FFrame& Stack, void* Ret)
{
    static auto CopyGameMemberInfo = NativeFn<FGameMemberInfo* (*)(FGameMemberInfo*, const FGameMemberInfo*)>(Native::GameMode::CopyGameMemberInfo);
    static auto NotifyGameMemberAdded = NativeFn<void (*)(AFortGameStateAthena*, uint8, uint8, FUniqueNetIdRepl*)>(Native::GameMode::NotifyGameMemberAdded);

    APlayerController* NewPlayer;
    Stack.StepCompiledIn(&NewPlayer);
    Stack.IncrementCode();

    auto GameMode = (AFortGameModeAthena*)Context;
    auto GameState = (AFortGameStateAthena*)GameMode->GameState;
    auto PlayerController = (AFortPlayerControllerAthena*)NewPlayer;
    auto PlayerState = (AFortPlayerStateAthena*)PlayerController->PlayerState;

    PlayerState->OnRep_SquadId();

    // The member entry holds a shared net id, so it is only added through the native copy (23.10: skipped until found)
    if (CopyGameMemberInfo)
    {
        FGameMemberInfo Member{};

        Member.MostRecentArrayReplicationKey = -1;
        Member.ReplicationID = -1;
        Member.ReplicationKey = -1;
        Member.TeamIndex = PlayerState->TeamIndex;
        Member.SquadId = PlayerState->SquadId;
        Member.MemberUniqueId = PlayerState->UniqueId;

        auto& Members = GameState->GameMemberInfoArray.Members;
        Members.Add(FGameMemberInfo{});

        auto& NewMember = Members[Members.Num() - 1];
        CopyGameMemberInfo(&NewMember, &Member);

        MarkItemDirty(GameState->GameMemberInfoArray, NewMember);

        if (NotifyGameMemberAdded)
            NotifyGameMemberAdded(GameState, NewMember.SquadId, NewMember.TeamIndex, &NewMember.MemberUniqueId);
    }

    if (!PlayerController->WorldInventory)
    {
        // 23.10: WorldInventory is a plain AFortInventory* (32.11 used a TScriptInterface)
        auto InventoryClass = PlayerController->WorldInventoryClass.Get();
        auto WorldInventory = SpawnActor<AFortInventory>(InventoryClass ? InventoryClass : AFortInventory::StaticClass(), FVector{}, FRotator{}, PlayerController);

        if (WorldInventory)
        {
            PlayerController->WorldInventory = WorldInventory;
            WorldInventory->InventoryType = EFortInventoryType::World;
        }
    }

    PlayerState->WorldPlayerId = 0;

    callOG(GameMode, Stack.CurrentNativeFunction, HandleStartingNewPlayer, NewPlayer);

    TournamentPlayerJoined(GameMode, PlayerState);

    for (auto& OtherPlayerState : GameState->PlayerArray)
    {
        auto SquadPlayerState = (AFortPlayerStateAthena*)OtherPlayerState;

        if (SquadPlayerState && SquadPlayerState->IsA(AFortPlayerStateAthena::StaticClass()) && SquadPlayerState->SquadId == PlayerState->SquadId && SquadPlayerState->Owner && SquadPlayerState->Owner->IsA(AFortPlayerControllerZone::StaticClass()))
            SendVoiceChatChannelJoin(GameMode, (AFortPlayerControllerZone*)SquadPlayerState->Owner);
    }
}

static void StartMatchPhases(AFortGameModeAthena* GameMode)
{
    auto GameState = (AFortGameStateAthena*)GameMode->GameState;

    if (bMatchPhasesStarted || !GameState)
        return;

    bMatchPhasesStarted = true;

    if (!bSkipWarmup)
    {
        auto Time = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());

        GameState->WarmupCountdownStartTime = Time;
        GameState->WarmupCountdownEndTime = Time + GameMode->WarmupCountdownDuration;

        SetGamePhase(GameState, EAthenaGamePhase::Warmup);
        SetGamePhaseStep(GameState, EAthenaGamePhaseStep::Warmup);
    }
    else
        StartAircraftPhase(GameState);
}

static void (*HandleMatchHasStartedOG)(AFortGameModeAthena*);
static void HandleMatchHasStarted(AFortGameModeAthena* GameMode)
{
    HandleMatchHasStartedOG(GameMode);
    StartMatchPhases(GameMode);
}

static void AddLootTierData(UDataTable* Table)
{
    if (!Table)
        return;

    Table->AddToRoot();

    for (auto& Pair : Table->RowMap)
    {
        auto TierData = (FFortLootTierData*)Pair.Value();

        TierDataMap[TierData->TierGroup.ComparisonIndex].Add(TierData);
    }
}

static void AddLootPackageData(UDataTable* Table)
{
    if (!Table)
        return;

    Table->AddToRoot();

    for (auto& Pair : Table->RowMap)
    {
        auto Package = (FFortLootPackageData*)Pair.Value();

        LootPackageMap[Package->LootPackageID.ComparisonIndex].Add(Package);
    }
}

static void SetupWorldLoot(AFortGameModeAthena* GameMode)
{
    if (bWorldLootReady)
        return;

    bWorldLootReady = true;

    auto Playlist = FindPlaylist();
    auto LootTierData = Playlist ? Playlist->LootTierData.Get() : nullptr;

    if (!LootTierData)
        LootTierData = FindObject<UDataTable>(L"/Game/Items/Datatables/AthenaLootTierData_Client.AthenaLootTierData_Client");

    AddLootTierData(LootTierData);

    auto LootPackages = Playlist ? Playlist->LootPackages.Get() : nullptr;

    if (!LootPackages)
        LootPackages = FindObject<UDataTable>(L"/Game/Items/Datatables/AthenaLootPackages_Client.AthenaLootPackages_Client");

    AddLootPackageData(LootPackages);

    for (auto& FeatureLootTierData : GameMode->GameFeatureLootTierData)
        AddLootTierData(FeatureLootTierData.Get());

    for (auto& FeatureLootPackageData : GameMode->GameFeatureLootPackageData)
        AddLootPackageData(FeatureLootPackageData.Get());

    SpawnFloorLootForContainer(FindObject<UClass>(L"/Game/Athena/Environments/Blueprints/Tiered_Athena_FloorLoot_Warmup.Tiered_Athena_FloorLoot_Warmup_C"));
    SpawnFloorLootForContainer(FindObject<UClass>(L"/Game/Athena/Environments/Blueprints/Tiered_Athena_FloorLoot_01.Tiered_Athena_FloorLoot_01_C"));

    TArray<ABGAConsumableSpawner*> ConsumableSpawners{};
    GetAll<ABGAConsumableSpawner>(ConsumableSpawners);

    for (auto& Spawner : ConsumableSpawners)
        WorldReady(Spawner);

    ConsumableSpawners.Free();

    TArray<ABuildingItemCollectorActor*> Collectors{};
    GetAll<ABuildingItemCollectorActor>(Collectors);

    for (auto& CollectorActor : Collectors)
        FillVendingMachine(CollectorActor);

    Collectors.Free();

    auto VendWobbleFinishedFunc = FindObject<UFunction>(L"/Game/Athena/Items/Gameplay/VendingMachine/B_Athena_VendingMachine.B_Athena_VendingMachine_C:VendWobble__FinishedFunc");

    if (VendWobbleFinishedFunc)
        ExecHook(VendWobbleFinishedFunc, VendWobble__FinishedFunc, VendWobble__FinishedFuncOG);
}

static void (*FinishWorldInitializationOG)(AFortGameModeAthena*, AActor*);
static void FinishWorldInitialization(AFortGameModeAthena* GameMode, AActor* WorldManager)
{
    FinishWorldInitializationOG(GameMode, WorldManager);

    SetupWorldLoot(GameMode);
}

void SpawnFloorLootForContainer(const UClass* ContainerType)
{
    if (!ContainerType)
        return;

    TArray<ABuildingContainer*> Containers;
    GetAll<ABuildingContainer>(ContainerType, Containers);

    for (auto& BuildingContainer : Containers)
        BuildingContainer->K2_DestroyActor();

    Containers.Free();
}

static void (*OnPawnDeathNoRespawnOG)(AFortGameModeAthena*, AFortPlayerPawnAthena*);
static void OnPawnDeathNoRespawn(AFortGameModeAthena* GameMode, AFortPlayerPawnAthena* Pawn)
{
    static auto RemoveFromAlivePlayers = NativeFn<void (*)(AFortGameModeAthena*, AFortPlayerControllerAthena*, AFortPlayerStateAthena*, AFortPlayerPawnAthena*, UFortItemDefinition*, EDeathCause, char)>(Native::GameMode::RemoveFromAlivePlayers);

    OnPawnDeathNoRespawnOG(GameMode, Pawn);

    auto PlayerController = Pawn->Controller && Pawn->Controller->IsA(AFortPlayerControllerAthena::StaticClass()) ? (AFortPlayerControllerAthena*)Pawn->Controller : nullptr;

    if (!PlayerController)
        return;

    auto PlayerState = (AFortPlayerStateAthena*)PlayerController->PlayerState;
    auto& DeathReport = PlayerController->PlayerDeathReport;
    auto KillerPlayerState = (AFortPlayerStateAthena*)DeathReport.KillerPlayerState;
    auto KillerPawn = (AFortPlayerPawnAthena*)DeathReport.KillerPawn.Get();
    auto KillerWeapon = GetKillerWeapon(DeathReport.DamageCauser.Get());
    auto DeathCause = PlayerState->DeathInfo.DeathCause;

    if (RemoveFromAlivePlayers)
        RemoveFromAlivePlayers(GameMode, PlayerController, KillerPlayerState == PlayerState ? nullptr : KillerPlayerState, KillerPawn, KillerWeapon, DeathCause, 0);

    Pawn->CharacterMovement->DisableMovement();

    ReportElimination(GameMode, PlayerState, KillerPlayerState, KillerPawn, KillerWeapon, DeathCause);
}

static void (*HandlePawnKilledOG)(AGameModeBase*, AActor*, AController*, AFortPawn*, FGameplayTagContainer*);
static void HandlePawnKilled(AGameModeBase* GameMode, AActor* Killer, AController* KilledController, AFortPawn* KilledPawn, FGameplayTagContainer* DeathTags)
{
    HandlePawnKilledOG(GameMode, Killer, KilledController, KilledPawn, DeathTags);

    SendRequestedMatchReports(-1.0);
}

void AFortGameModeAthena__Init()
{
    Hook(ImageBase + Native::GameMode::HandleMatchHasStarted, HandleMatchHasStarted, HandleMatchHasStartedOG);
    ExecHook(FindFunction(AGameMode::StaticClass(), "ReadyToStartMatch"), ReadyToStartMatch, ReadyToStartMatchOG);
    Patch<uint16_t>(ImageBase + Native::GameMode::ReadyToStartMatchPatch, 0x9090);
    Hook(ImageBase + Native::GameMode::FinishWorldInitialization, FinishWorldInitialization, FinishWorldInitializationOG);

    if constexpr (Native::GameMode::InitNopPatch != 0)
    {
        for (int i = 0; i < 6; i++)
            Patch<uint8_t>(ImageBase + Native::GameMode::InitNopPatch + i, 0x90);
    }
}

void AFortGameModeAthena__PostLoad()
{
    ExecHook(FindFunction(AGameModeBase::StaticClass(), "SpawnDefaultPawnFor"), SpawnDefaultPawnFor);
    Patch<uint16_t>(ImageBase + Native::GameMode::SpawnDefaultPawnForPatch, 0x9090);
    ExecHook(FindFunction(AGameModeBase::StaticClass(), "HandleStartingNewPlayer"), HandleStartingNewPlayer, HandleStartingNewPlayerOG);
    Patch<uint16_t>(ImageBase + Native::GameMode::HandleStartingNewPlayerPatch, 0x9090);

    Hook(ImageBase + Native::GameMode::OnPawnDeathNoRespawn, OnPawnDeathNoRespawn, OnPawnDeathNoRespawnOG);
    Hook(ImageBase + Native::GameMode::HandlePawnKilled, HandlePawnKilled, HandlePawnKilledOG);
}

void AFortGameModeAthena__Tick()
{
    // 23.10: without the HandleMatchHasStarted hook the warmup is started here once the match is in progress
    if constexpr (Native::GameMode::HandleMatchHasStarted == 0)
    {
        if (bMatchPhasesStarted)
            return;

        auto World = UWorld::GetWorld();
        auto GameMode = World && World->AuthorityGameMode && World->AuthorityGameMode->IsA(AFortGameModeAthena::StaticClass()) ? (AFortGameModeAthena*)World->AuthorityGameMode : nullptr;

        static auto InProgress = FName(L"InProgress");

        if (GameMode && GameMode->bWorldIsReady && GameMode->MatchState == InProgress)
            StartMatchPhases(GameMode);
    }
}
