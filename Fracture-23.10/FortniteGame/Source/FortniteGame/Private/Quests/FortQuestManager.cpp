#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Quests/FortQuestManager.h"
#include "Engine/Source/Runtime/Engine/Public/ReplaySubsystem.h"
#include "FortniteGame/Plugins/GameFeatures/Accolades/Source/AccoladesRuntime/Public/Components/FortGameStateComponent_Accolades.h"
#include "FortniteGame/Plugins/GameFeatures/VictoryCrownsGameplay/Source/VictoryCrownsRuntime/Public/FortControllerComponent_VictoryCrowns.h"
#include "SDK/SDK/FortniteGame_parameters.hpp"

INIT_POSTLOAD(UFortQuestManager);
INIT_TICKER(UFortQuestManager);

// Native (non reflected) stat event. Layout is the 32.11 one; verify against the 23.10 ctor (Native::Quests::ConstructStatEvent).
struct FFortQuestStatEvent
{
    EFortQuestObjectiveStatEvent Type;
    uint8 Pad_1[0x3];
    FWeakObjectPtr TargetObject;
    uint8 Pad_C[0x4];
    FGameplayTagContainer TargetTags;
    FGameplayTagContainer SourceTags;
    FGameplayTagContainer ContextTags;
    FDataTableRowHandle ObjectiveStat;
    FName ObjectiveBackendName;
    int32 Count;
    uint8 Pad_88[0x88];
};
static_assert(offsetof(FFortQuestStatEvent, TargetTags) == 0x10 && offsetof(FFortQuestStatEvent, ObjectiveStat) == 0x70 && offsetof(FFortQuestStatEvent, Count) == 0x84 && sizeof(FFortQuestStatEvent) == 0x110);

struct FFortQuestObjectiveCompletionEntry
{
    FString StatName;
    int32 Count;
    int32 TimestampOffset;
    uint8 Pad_18[0x8];
    TArray<FWeakObjectPtr> Quests;
};
static_assert(offsetof(FFortQuestObjectiveCompletionEntry, Quests) == 0x20 && sizeof(FFortQuestObjectiveCompletionEntry) == sizeof(FFortQuestObjectiveCompletion));

struct FFortQuestSaveRequest
{
    int32 SaveId;
    uint8 Pad_4[0x4];
    TArray<FFortQuestObjectiveCompletion> Changes;
    uint8 Pad_18[0x10];
};
static_assert(sizeof(FFortQuestSaveRequest) == 0x28);

struct FVerbMessageView
{
    UScriptStruct* ScriptStruct;
    FVerbMessage* Message;
};

// 23.10 only has the early verb set (Damage/Destroy/Custom/...), not the 32.11 FFortVerbMessage_* family.
enum class EQuestVerb : uint8
{
    Damage,
    Hit,
    Destroy,
    Custom
};

struct FVerbProcessor
{
    EQuestVerb Verb;
    UScriptStruct* MessageStruct;
    UScriptStruct* FilterStruct;
    EFortQuestObjectiveStatEvent Type;
    bool bBroadcastByGame;
};

struct FQuestManagerFlushState
{
    FWeakObjectPtr QuestManager;
    FWeakObjectPtr PlayerController;
    std::unordered_map<int32, double> Remainders;
    double NextFlushTime = -1.0;
    int32 UpdateSaveId = -1;
    int32 EndSaveId = -1;
    double EndRequestTime = -1.0;
    bool bUpdateInFlight = false;
    bool bEndRequested = false;
    bool bEndInFlight = false;
    bool bEnded = false;
};

static std::unordered_map<UFortQuestManager*, FQuestManagerFlushState> FlushStates;
FPendingDamageTaken PendingDamageTaken;

static FQuestManagerFlushState& GetFlushState(UFortQuestManager* QuestManager)
{
    auto& State = FlushStates[QuestManager];

    if (!State.QuestManager.IsValid())
        State = { FWeakObjectPtr(QuestManager) };

    return State;
}

static AFortPlayerControllerAthena* GetPlayerController(UFortQuestManager* QuestManager)
{
    AController* PlayerController = QuestManager ? QuestManager->GetPlayerControllerBP() : nullptr;

    if (!PlayerController)
    {
        auto It = FlushStates.find(QuestManager);
        PlayerController = It != FlushStates.end() && It->second.QuestManager.Get() == QuestManager ? (AController*)It->second.PlayerController.Get() : nullptr;
    }

    return PlayerController && PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()) ? (AFortPlayerControllerAthena*)PlayerController : nullptr;
}

static void LinkQuestManagerController(UFortQuestManager* QuestManager, AFortPlayerControllerAthena* PlayerController)
{
    if (!QuestManager || !PlayerController)
        return;

    auto& State = GetFlushState(QuestManager);

    if (State.PlayerController.Get() != PlayerController)
        State.PlayerController = FWeakObjectPtr(PlayerController);

    auto PlayerInfo = QuestManager->Outer;

    if constexpr (Member::Quests::RegisteredPlayerInfo_PlayerController != 0)
    {
        if (!QuestManager->GetPlayerControllerBP() && PlayerInfo && PlayerInfo->IsA(UFortRegisteredPlayerInfo::StaticClass()))
            *(FWeakObjectPtr*)(__int64(PlayerInfo) + Member::Quests::RegisteredPlayerInfo_PlayerController) = FWeakObjectPtr(PlayerController);
    }
}

static UFortPlaylistAthena* GetCurrentPlaylist()
{
    return ((AFortGameStateAthena*)UWorld::GetWorld()->GameState)->CurrentPlaylistInfo.BasePlaylist;
}

static UFortMcpProfileSubgame* GetBoundProfile(UFortQuestManager* QuestManager)
{
    return QuestManager->BoundProfile.Get();
}

static TArray<UFortQuestItem*> GetProfileQuests(UFortQuestManager* QuestManager)
{
    TArray<UFortQuestItem*> Quests;

    if (GetBoundProfile(QuestManager))
        QuestManager->GetCurrentQuests(&Quests);

    return Quests;
}

static void ReapplyPendingChanges(UFortQuestManager* QuestManager)
{
    static auto ReapplyPendingChangesInternal = NativeFn<void (*)(UFortQuestManager*)>(Native::Quests::ReapplyPendingChanges);

    if (ReapplyPendingChangesInternal)
        ReapplyPendingChangesInternal(QuestManager);
}

static void ScheduleFlush(UFortQuestManager* QuestManager)
{
    auto& State = GetFlushState(QuestManager);

    if (State.NextFlushTime >= 0.0)
        return;

    State.NextFlushTime = UGameplayStatics::GetTimeSeconds(UWorld::GetWorld()) + QuestManager->DamageEventFlushDelaySeconds;
}

static bool DoesTagQueryMatch(const FGameplayTagQuery& TagQuery, const FGameplayTagContainer& Tags)
{
    return TagQuery.QueryTokenStream.Num() == 0 || UBlueprintGameplayTagLibrary::DoesContainerMatchTagQuery(Tags, TagQuery);
}

template <typename TRange, typename TValue>
static bool IsInRange(const TRange& Range, TValue Value)
{
    if ((Range.LowerBound.Type == ERangeBoundTypes::Inclusive && Value < Range.LowerBound.Value) || (Range.LowerBound.Type == ERangeBoundTypes::Exclusive && Value <= Range.LowerBound.Value))
        return false;

    if ((Range.UpperBound.Type == ERangeBoundTypes::Inclusive && Value > Range.UpperBound.Value) || (Range.UpperBound.Type == ERangeBoundTypes::Exclusive && Value >= Range.UpperBound.Value))
        return false;

    return true;
}

static int32 AccumulateProgress(UFortQuestManager* QuestManager, FName BackendName, double Amount)
{
    auto& Remainder = GetFlushState(QuestManager).Remainders[BackendName.ComparisonIndex];
    Remainder += Amount;

    auto Whole = (int32)Remainder;
    Remainder -= Whole;

    return Whole;
}

static void GetSubjectTags(UObject* Subject, FGameplayTagContainer* Tags)
{
    static auto GetSubjectTagsInternal = NativeFn<void (*)(UObject*, FGameplayTagContainer*)>(Native::Quests::GetSubjectTags);

    if (GetSubjectTagsInternal)
        GetSubjectTagsInternal(Subject, Tags);
    else if (Subject)
        GetOwnedGameplayTags(Subject, *Tags);
}

static void SetSubject(FSubjectTagsPair* Pair, UObject* Subject)
{
    static auto SetSubjectInternal = NativeFn<void (*)(FSubjectTagsPair*, UObject*)>(Native::Quests::SetSubject);

    if (SetSubjectInternal)
        return SetSubjectInternal(Pair, Subject);

    static_cast<FWeakObjectPtr&>(Pair->Subject) = FWeakObjectPtr(Subject);
    GetSubjectTags(Subject, &Pair->Tags);
}

static UScriptStruct* FindFortniteGameStruct(const wchar_t* Name)
{
    return FindObject<UScriptStruct>((std::wstring(L"/Script/FortniteGame.") + Name).c_str());
}

static const std::vector<FVerbProcessor>& GetVerbProcessors()
{
    static std::vector<FVerbProcessor> Processors = {
        { EQuestVerb::Damage, FindFortniteGameStruct(L"DamageVerbMessage"), FindFortniteGameStruct(L"ObjectiveFilterDamage"), EFortQuestObjectiveStatEvent::Damage, false },
        { EQuestVerb::Hit, FindFortniteGameStruct(L"DamageVerbMessage"), FindFortniteGameStruct(L"ObjectiveFilterHit"), EFortQuestObjectiveStatEvent::Hit, false },
        { EQuestVerb::Destroy, FindFortniteGameStruct(L"DestroyVerbMessage"), FindFortniteGameStruct(L"ObjectiveFilterDestroy"), EFortQuestObjectiveStatEvent::Destroy, true },
        { EQuestVerb::Custom, FindFortniteGameStruct(L"CustomVerbMessage"), FindFortniteGameStruct(L"ObjectiveFilterCustom"), EFortQuestObjectiveStatEvent::Custom, true },
    };

    return Processors;
}

static const FVerbProcessor& GetVerbProcessor(EQuestVerb Verb)
{
    return GetVerbProcessors()[(int32)Verb];
}

AFortPlayerControllerAthena* ResolvePlayerController(UObject* Object)
{
    if (Object && Object->IsA(APawn::StaticClass()))
        Object = ((APawn*)Object)->Controller;
    else if (Object && Object->IsA(APlayerState::StaticClass()))
        Object = ((APlayerState*)Object)->Owner;

    return Object && Object->IsA(AFortPlayerControllerAthena::StaticClass()) ? (AFortPlayerControllerAthena*)Object : nullptr;
}

static EDistanceTravelMode GetTravelMode(AFortPlayerPawn* Pawn)
{
    if (Pawn->IsInVehicle())
        return EDistanceTravelMode::Vehicle;

    auto Movement = Pawn->CharacterMovement;

    if (!Movement)
        return EDistanceTravelMode::EDistanceTravelMode_MAX;

    switch (Movement->MovementMode)
    {
    case EMovementMode::MOVE_Walking:
    case EMovementMode::MOVE_NavWalking:
        return Pawn->bIsCrouched ? EDistanceTravelMode::Crouch : EDistanceTravelMode::Running;
    case EMovementMode::MOVE_Falling:
    case EMovementMode::MOVE_Flying:
        return EDistanceTravelMode::FlyingOrFalling;
    case EMovementMode::MOVE_Swimming:
        return EDistanceTravelMode::Swimming;
    case EMovementMode::MOVE_Custom:
        break;
    default:
        return EDistanceTravelMode::EDistanceTravelMode_MAX;
    }

    switch ((EFortCustomMovement)Movement->CustomMovementMode)
    {
    case EFortCustomMovement::Driving:
    case EFortCustomMovement::Passenger:
        return EDistanceTravelMode::Vehicle;
    case EFortCustomMovement::Parachuting:
    case EFortCustomMovement::Skydiving:
    case EFortCustomMovement::SkydiveFollowing:
    case EFortCustomMovement::Hover:
    case EFortCustomMovement::Ballooning:
    case EFortCustomMovement::Floating:
        return EDistanceTravelMode::FlyingOrFalling;
    case EFortCustomMovement::SurfaceSwimming:
        return EDistanceTravelMode::Swimming;
    case EFortCustomMovement::Sliding:
    case EFortCustomMovement::Skating:
        return EDistanceTravelMode::Running;
    default:
        return EDistanceTravelMode::EDistanceTravelMode_MAX;
    }
}

static int32 EvaluateVerbFilter(void* Memory, UFortQuestManager* QuestManager, FName BackendName, AFortPlayerControllerAthena* PlayerController, const FVerbProcessor& Verb, FVerbMessage* Message)
{
    switch (Verb.Verb)
    {
    case EQuestVerb::Damage:
    case EQuestVerb::Hit:
    {
        auto Data = (FObjectiveFilterDamage*)Memory;
        auto Damage = (FDamageVerbMessage*)Message;

        if (!IsInRange(Data->Distance, Damage->Distance) || !DoesTagQueryMatch(Data->Target.TagQuery, Damage->Target.Tags) || !DoesTagQueryMatch(Data->DamageSource.TagQuery, Damage->DamageSource.Tags) ||
            !DoesTagQueryMatch(Data->DamageType.TagQuery, Damage->DamageType.Tags))
            return 0;

        return Verb.Verb == EQuestVerb::Damage ? Damage->Damage : 1;
    }
    case EQuestVerb::Destroy:
    {
        auto Data = (FObjectiveFilterDestroy*)Memory;
        auto Destroy = (FDestroyVerbMessage*)Message;

        return DoesTagQueryMatch(Data->Target.TagQuery, Destroy->Target.Tags) ? 1 : 0;
    }
    case EQuestVerb::Custom:
    {
        auto Data = (FObjectiveFilterCustom*)Memory;
        auto Custom = (FCustomVerbMessage*)Message;

        if (Data->Verb.TagName != Custom->Verb.TagName || Data->Subjects.Num() > 0 || Data->Values.Num() > 0)
            return 0;

        return (std::max)(Custom->Amount, 1);
    }
    default:
        return 0;
    }
}

static int32 EvaluateObjectiveFilter(const FInstancedStruct& Filter, UFortQuestManager* QuestManager, FName BackendName, AFortPlayerControllerAthena* PlayerController, FFortQuestStatEvent* Event, UObject* TargetObject,
                                     const FVerbProcessor* Verb, FVerbMessage* Message)
{
    static auto Emote = FindFortniteGameStruct(L"ObjectiveFilterEmote");
    static auto Spray = FindFortniteGameStruct(L"ObjectiveFilterSpray");
    static auto AddToInventory = FindFortniteGameStruct(L"ObjectiveFilterAddToInventory");
    static auto Interact = FindFortniteGameStruct(L"ObjectiveFilterInteract");
    static auto DistanceTraveled = FindFortniteGameStruct(L"ObjectiveFilterDistanceTraveled");

    auto Struct = Filter.ScriptStruct;
    auto Memory = Filter.StructMemory;

    if (!Struct || !Memory)
        return 0;

    UScriptStruct* ExpectedStruct = Verb ? Verb->FilterStruct : nullptr;

    switch (Verb ? EFortQuestObjectiveStatEvent::EFortQuestObjectiveStatEvent_MAX : Event->Type)
    {
    case EFortQuestObjectiveStatEvent::Emote:
        ExpectedStruct = Emote;
        break;
    case EFortQuestObjectiveStatEvent::Spray:
        ExpectedStruct = Spray;
        break;
    case EFortQuestObjectiveStatEvent::Collect:
        ExpectedStruct = AddToInventory;
        break;
    case EFortQuestObjectiveStatEvent::Interact:
        ExpectedStruct = Interact;
        break;
    case EFortQuestObjectiveStatEvent::DistanceTraveled:
    case EFortQuestObjectiveStatEvent::AthenaDistanceTraveled:
        ExpectedStruct = DistanceTraveled;
        break;
    default:
        break;
    }

    if (!ExpectedStruct || Struct != ExpectedStruct)
        return 0;

    auto ObjectiveFilter = (FObjectiveFilter*)Memory;

    if (!DoesTagQueryMatch(ObjectiveFilter->Author.TagQuery, Event->SourceTags))
        return 0;

    if (!DoesTagQueryMatch(ObjectiveFilter->Context.TagQuery, Event->ContextTags))
        return 0;

    if (Verb)
        return EvaluateVerbFilter(Memory, QuestManager, BackendName, PlayerController, *Verb, Message);

    switch (Event->Type)
    {
    case EFortQuestObjectiveStatEvent::Emote:
        return 1;
    case EFortQuestObjectiveStatEvent::Spray:
    {
        auto Data = (FObjectiveFilterSpray*)Memory;

        return Data->Target.TagQuery.QueryTokenStream.Num() == 0 && DoesTagQueryMatch(Data->Spray.TagQuery, Event->TargetTags) ? 1 : 0;
    }
    case EFortQuestObjectiveStatEvent::Collect:
        return DoesTagQueryMatch(((FObjectiveFilterAddToInventory*)Memory)->Item.TagQuery, Event->TargetTags) ? Event->Count : 0;
    case EFortQuestObjectiveStatEvent::Interact:
        return DoesTagQueryMatch(((FObjectiveFilterInteract*)Memory)->Target.TagQuery, Event->TargetTags) ? 1 : 0;
    case EFortQuestObjectiveStatEvent::DistanceTraveled:
    case EFortQuestObjectiveStatEvent::AthenaDistanceTraveled:
    {
        auto Data = (FObjectiveFilterDistanceTraveled*)Memory;
        auto Pawn = TargetObject && TargetObject->IsA(AFortPlayerPawn::StaticClass()) ? (AFortPlayerPawn*)TargetObject : nullptr;
        bool bHorizontal = Data->TravelDirection == EDistanceTravelDirection::Horizontal;

        if (!Pawn || (Event->Type == EFortQuestObjectiveStatEvent::AthenaDistanceTraveled) != bHorizontal || (!bHorizontal && Data->TravelDirection != EDistanceTravelDirection::Any))
            return 0;

        if (Data->TravelMode != EDistanceTravelMode::Any && Data->TravelMode != GetTravelMode(Pawn))
            return 0;

        if (Data->Vehicle.TagQuery.QueryTokenStream.Num() > 0)
        {
            auto Vehicle = Pawn->BP_GetVehicle();

            FGameplayTagContainer VehicleTags{};
            GetSubjectTags(Vehicle, &VehicleTags);

            bool bMatched = Vehicle && DoesTagQueryMatch(Data->Vehicle.TagQuery, VehicleTags);
            FreeGameplayTags(VehicleTags);

            if (!bMatched)
                return 0;
        }

        return bHorizontal ? Event->Count : AccumulateProgress(QuestManager, BackendName, Event->Count / 100.0);
    }
    default:
        return 0;
    }
}

static void AddPendingChange(UFortQuestManager* QuestManager, UFortQuestItem* Quest, FName BackendName, int32 Count, std::vector<int32>& CountedNames)
{
    auto& PendingChanges = *(TArray<FFortQuestObjectiveCompletionEntry>*)&QuestManager->PendingChanges;
    auto RawName = BackendName.ToString();
    auto StatName = std::wstring(RawName.begin(), RawName.end());
    FFortQuestObjectiveCompletionEntry* Entry = nullptr;

    for (auto& Change : PendingChanges)
    {
        if (Change.StatName.Num() > 0 && _wcsicmp(Change.StatName.CStr(), StatName.c_str()) == 0)
        {
            Entry = &Change;
            break;
        }
    }

    if (!Entry)
    {
        FFortQuestObjectiveCompletionEntry NewEntry{};
        NewEntry.StatName = FString(StatName.c_str());
        Entry = &PendingChanges.Add(NewEntry);
    }

    if (std::find(CountedNames.begin(), CountedNames.end(), BackendName.ComparisonIndex) == CountedNames.end())
    {
        Entry->Count += Count;
        CountedNames.push_back(BackendName.ComparisonIndex);
    }

    for (auto& QuestPtr : Entry->Quests)
    {
        if (QuestPtr.Get() == Quest)
            return;
    }

    Entry->Quests.Add(FWeakObjectPtr(Quest));
}

static FGameplayTag GetProductTag(UObject* Context)
{
    static auto GetProductTagInternal = NativeFn<FGameplayTag* (*)(FGameplayTag*, UObject*)>(Native::Quests::GetProductTag);

    FGameplayTag ProductTag{};

    if (GetProductTagInternal)
        GetProductTagInternal(&ProductTag, Context);

    return ProductTag;
}

static bool IsCompatibleWithProduct(UFortQuestItemDefinition* Definition, AFortPlayerControllerAthena* PlayerController, FGameplayTag& ProductTag)
{
    static auto IsCompatibleWithProductInternal = NativeFn<bool (*)(UFortQuestItemDefinition*, UObject*, FGameplayTag*)>(Native::Quests::IsCompatibleWithProduct);

    if (!IsCompatibleWithProductInternal || ProductTag.TagName.IsNone() || Definition->Objectives.Num() == 0 || Definition->Objectives[0].ObjectiveFilters.Num() == 0)
        return true;

    return IsCompatibleWithProductInternal(Definition, PlayerController, &ProductTag);
}

static bool IsObjectiveInStage(FFortMcpQuestObjectiveInfo* Objective, UFortQuestItem* Quest, UFortQuestItemDefinition* Definition)
{
    static auto IsObjectiveInStageInternal = NativeFn<bool (*)(FFortMcpQuestObjectiveInfo*, int32, UFortQuestItemDefinition*)>(Native::Quests::IsObjectiveInStage);

    if (IsObjectiveInStageInternal)
        return IsObjectiveInStageInternal(Objective, Quest->CurrentStage, Definition);

    return Objective->Stage < 0 || Quest->CurrentStage < 0 || Objective->Stage == Quest->CurrentStage;
}

static bool DoesObjectiveStatHandleMatch(FDataTableRowHandle* A, FDataTableRowHandle* B)
{
    static auto DoesObjectiveStatHandleMatchInternal = NativeFn<bool (*)(FDataTableRowHandle*, FDataTableRowHandle*)>(Native::Quests::DoesObjectiveStatHandleMatch);

    if (DoesObjectiveStatHandleMatchInternal)
        return DoesObjectiveStatHandleMatchInternal(A, B);

    return A->DataTable == B->DataTable && A->RowName == B->RowName;
}

static bool DoesObjectiveMatchStatEvent(FFortMcpQuestObjectiveInfo* Objective, FFortQuestStatEvent* Event, FString* ContextString)
{
    static auto DoesObjectiveMatchStatEventInternal = NativeFn<bool (*)(FFortMcpQuestObjectiveInfo*, FFortQuestStatEvent*, FString*)>(Native::Quests::DoesObjectiveMatchStatEvent);

    return DoesObjectiveMatchStatEventInternal && DoesObjectiveMatchStatEventInternal(Objective, Event, ContextString);
}

static bool ProcessStatEventForQuests(UFortQuestManager* QuestManager, AFortPlayerControllerAthena* PlayerController, FFortQuestStatEvent* Event, UObject* TargetObject, const FVerbProcessor* Verb,
                                      FVerbMessage* Message)
{
    std::vector<int32> CountedNames;
    FString ContextString;
    bool bChanged = false;
    bool bHasObjectiveStat = Event->ObjectiveStat.DataTable || !Event->ObjectiveStat.RowName.IsNone();

    auto ProfileQuests = GetProfileQuests(QuestManager);
    auto ProductTag = GetProductTag(PlayerController);

    for (auto Quest : ProfileQuests)
    {
        if (!Quest || Quest->HasCompletedQuest())
            continue;

        auto Definition = (UFortQuestItemDefinition*)Quest->ItemDefinition;

        if (!Definition)
            continue;

        if (!IsCompatibleWithProduct(Definition, PlayerController, ProductTag))
            continue;

        for (auto& Objective : Definition->Objectives)
        {
            if (!IsObjectiveInStage(&Objective, Quest, Definition))
                continue;

            UFortQuestObjectiveInfo* ObjectiveInfo = nullptr;

            for (auto Info : Quest->Objectives)
            {
                if (Info && Info->BackendName == Objective.BackendName)
                {
                    ObjectiveInfo = Info;
                    break;
                }
            }

            auto AchievedCount = ObjectiveInfo ? ObjectiveInfo->AchievedCount : QuestManager->GetObjectiveCompletionCount(Definition, Objective.BackendName);
            auto RequiredCount = ObjectiveInfo ? ObjectiveInfo->RequiredCount : Objective.Count;

            if (AchievedCount >= RequiredCount)
                continue;

            int32 Increment = 0;

            if (Objective.ObjectiveFilters.Num() > 0)
            {
                for (auto& Filter : Objective.ObjectiveFilters)
                {
                    if ((Increment = EvaluateObjectiveFilter(Filter, QuestManager, Objective.BackendName, PlayerController, Event, TargetObject, Verb, Message)) > 0)
                        break;
                }
            }
            else if (!Verb)
            {
                bool bMatched = bHasObjectiveStat && Objective.InlineObjectiveStats.Num() <= 0 ? DoesObjectiveStatHandleMatch(&Objective.ObjectiveStatHandle, &Event->ObjectiveStat)
                                                                                              : DoesObjectiveMatchStatEvent(&Objective, Event, &ContextString);
                Increment = bMatched ? Event->Count : 0;
            }

            if (Increment <= 0)
                continue;

            AddPendingChange(QuestManager, Quest, Objective.BackendName, Increment, CountedNames);
            bChanged = true;
        }
    }

    ProfileQuests.Free();

    return bChanged;
}

static void ProcessStatEvent(UFortQuestManager* QuestManager, AFortPlayerControllerAthena* PlayerController, FFortQuestStatEvent* Event, UObject* TargetObject, const FVerbProcessor* Verb,
                             FVerbMessage* Message)
{
    if (ProcessStatEventForQuests(QuestManager, PlayerController, Event, TargetObject, Verb, Message))
    {
        ReapplyPendingChanges(QuestManager);
        ScheduleFlush(QuestManager);
    }

    ProcessAccoladeEvent(PlayerController, &Event->ContextTags, [&](const FInstancedStruct& Filter, FName BackendName)
                         { return EvaluateObjectiveFilter(Filter, QuestManager, BackendName, PlayerController, Event, TargetObject, Verb, Message); });
}

static FFortQuestStatEvent* ConstructStatEvent(FFortQuestStatEvent* Storage, EFortQuestObjectiveStatEvent Type, UObject* TargetObject, FGameplayTagContainer* TargetTags, FGameplayTagContainer* SourceTags,
                                               FGameplayTagContainer* ContextTags, FDataTableRowHandle* ObjectiveStat, FName BackendName, int32 Count, FGuid* EventId)
{
    static auto ConstructStatEventInternal = NativeFn<FFortQuestStatEvent* (*)(FFortQuestStatEvent*, EFortQuestObjectiveStatEvent, UObject*, FGameplayTagContainer*, FGameplayTagContainer*, FGameplayTagContainer*,
                                                                               FDataTableRowHandle*, FName, int32, FGuid*)>(Native::Quests::ConstructStatEvent);

    if (ConstructStatEventInternal)
        return ConstructStatEventInternal(Storage, Type, TargetObject, TargetTags, SourceTags, ContextTags, ObjectiveStat, BackendName, Count, EventId);

    memset(Storage, 0, sizeof(FFortQuestStatEvent));
    Storage->Type = Type;
    Storage->TargetObject = FWeakObjectPtr(TargetObject);
    Storage->TargetTags.AppendTags(*TargetTags);
    Storage->SourceTags.AppendTags(*SourceTags);
    Storage->ContextTags.AppendTags(*ContextTags);
    Storage->ObjectiveStat = *ObjectiveStat;
    Storage->ObjectiveBackendName = BackendName;
    Storage->Count = Count;

    return Storage;
}

static void DestroyStatEvent(FFortQuestStatEvent* Event)
{
    static auto DestroyStatEventInternal = NativeFn<void (*)(FFortQuestStatEvent*)>(Native::Quests::DestroyStatEvent);
    static auto ConstructStatEventInternal = NativeFn<void*>(Native::Quests::ConstructStatEvent);

    if (DestroyStatEventInternal && ConstructStatEventInternal)
        return DestroyStatEventInternal(Event);

    FreeGameplayTags(Event->TargetTags);
    FreeGameplayTags(Event->SourceTags);
    FreeGameplayTags(Event->ContextTags);
}

static void InitVerbMessage(FVerbMessage* Message, AFortPlayerControllerAthena* PlayerController)
{
    static auto GetVerbContextTags = NativeFn<void (*)(UObject*, FGameplayTagContainer*)>(Native::Quests::GetVerbContextTags);
    static auto SetVerbAuthor = NativeFn<void (*)(FVerbMessage*, UObject*)>(Native::Quests::SetVerbAuthor);

    if (GetVerbContextTags)
        GetVerbContextTags(PlayerController, &Message->ContextTags);

    if (SetVerbAuthor)
        SetVerbAuthor(Message, PlayerController);
    else
        SetSubject(&Message->Author, PlayerController);
}

static void FreeVerbMessage(FVerbMessage* Message)
{
    FreeGameplayTags(Message->ContextTags);
    FreeGameplayTags(Message->Author.Tags);
}

static void ProcessVerbMessage(AFortPlayerControllerAthena* PlayerController, const FVerbProcessor& Verb, FVerbMessage* Message, UObject* TargetObject)
{
    auto QuestManager = PlayerController->GetQuestManager(ESubGame::Athena);

    if (!QuestManager)
        return;

    LinkQuestManagerController(QuestManager, PlayerController);

    FGameplayTagContainer TargetTags{};
    FGameplayTagContainer ContextTags{};
    ContextTags.AppendTags(Message->ContextTags);

    if (auto Playlist = GetCurrentPlaylist())
        ContextTags.AppendTags(Playlist->GameplayTagContainer);

    FDataTableRowHandle EmptyObjectiveStat{};
    FGuid EventId{};
    alignas(16) uint8 EventStorage[sizeof(FFortQuestStatEvent)];

    auto Event = ConstructStatEvent((FFortQuestStatEvent*)EventStorage, Verb.Type, TargetObject, &TargetTags, &Message->Author.Tags, &ContextTags, &EmptyObjectiveStat, FName(), 1, &EventId);

    ProcessStatEvent(QuestManager, PlayerController, Event, TargetObject, &Verb, Message);

    DestroyStatEvent(Event);
    FreeGameplayTags(ContextTags);
}

void SendDamageVerbs(AFortPlayerControllerAthena* PlayerController, AFortPawn* Pawn, FPendingDamageTaken& Pending, float Damage, bool bCriticalHit)
{
    // 23.10 has one FDamageVerbMessage for both the damage and the hit objectives (no damage zone / team flags).
    FDamageVerbMessage DamageVerb{};
    InitVerbMessage(&DamageVerb, PlayerController);
    static_cast<FWeakObjectPtr&>(DamageVerb.DamageSource.Subject) = Pending.DamageSource;
    DamageVerb.DamageSource.Tags.AppendTags(Pending.DamageSourceTags);
    DamageVerb.DamageType.Tags.AppendTags(Pending.DamageTypeTags);
    SetSubject(&DamageVerb.Target, Pawn);
    DamageVerb.Damage = (std::max)((int32)Damage, Pending.Damage);
    DamageVerb.Distance = Pending.Distance;

    ProcessVerbMessage(PlayerController, GetVerbProcessor(EQuestVerb::Damage), &DamageVerb, Pawn);
    ProcessVerbMessage(PlayerController, GetVerbProcessor(EQuestVerb::Hit), &DamageVerb, Pawn);

    FreeGameplayTags(DamageVerb.DamageSource.Tags);
    FreeGameplayTags(DamageVerb.DamageType.Tags);
    FreeGameplayTags(DamageVerb.Target.Tags);
    FreeVerbMessage(&DamageVerb);
}

static void OnVerbMessage(UScriptStruct* Struct, FVerbMessage* Message)
{
    static auto DamageVerbMessage = FindFortniteGameStruct(L"DamageVerbMessage");

    if (Struct == DamageVerbMessage)
    {
        auto Taken = (FDamageVerbMessage*)Message;
        auto DamageSource = ResolvePlayerController(Taken->DamageSource.Subject.Get()) ? (FWeakObjectPtr&)Taken->DamageSource.Subject : (FWeakObjectPtr&)Message->Author.Subject;

        FreeGameplayTags(PendingDamageTaken.DamageSourceTags);
        FreeGameplayTags(PendingDamageTaken.DamageTypeTags);
        PendingDamageTaken.Victim = FWeakObjectPtr();

        if (!ResolvePlayerController(DamageSource.Get()))
            return;

        PendingDamageTaken.Victim = Taken->Target.Subject;
        PendingDamageTaken.DamageSource = DamageSource;
        PendingDamageTaken.DamageSourceTags.AppendTags(Taken->DamageSource.Tags);
        PendingDamageTaken.DamageTypeTags.AppendTags(Taken->DamageType.Tags);
        PendingDamageTaken.Damage = Taken->Damage;
        PendingDamageTaken.Distance = Taken->Distance;
        return;
    }

    for (auto& Verb : GetVerbProcessors())
    {
        if (!Verb.bBroadcastByGame || Verb.MessageStruct != Struct)
            continue;

        if (auto PlayerController = ResolvePlayerController(Message->Author.Subject.Get()))
            ProcessVerbMessage(PlayerController, Verb, Message, nullptr);

        return;
    }
}

static __int64 (*BroadcastVerbMessageOG)(UObject*, FVerbMessageView*);
static __int64 BroadcastVerbMessage(UObject* Author, FVerbMessageView* View)
{
    auto Result = BroadcastVerbMessageOG(Author, View);

    if (View && View->ScriptStruct && View->Message)
        OnVerbMessage(View->ScriptStruct, View->Message);

    return Result;
}

// 23.10 has no PlayerReceivedGameplayEvent objective filter or verb message.
bool HasGameplayEventObjective(UFortQuestManager* QuestManager, FGameplayTag EventTag)
{
    return false;
}

void SendPlayerReceivedGameplayEvent(AFortPlayerControllerAthena* PlayerController, FGameplayTag EventTag, const FGameplayEventData& Payload)
{
}

static bool CallMcpOperation(UFortQuestManager* QuestManager, UFortMcpProfile* Profile, UFunction* Function, void* Parms, FDedicatedServerUrlContext* Context, void (*OnComplete)(UFortQuestManager*, uint8*))
{
    static auto AllocateDelegateInstance = NativeFn<uint8* (*)(int32, FNativeDelegate*)>(Native::Quests::AllocateDelegateInstance);
    static auto ConstructQuestManagerDelegateInstance = NativeFn<void (*)(uint8*, UFortQuestManager*)>(Native::Quests::ConstructQuestManagerDelegateInstance);
    static auto DestroyDelegate = NativeFn<void (*)(FNativeDelegate*)>(Native::Quests::DestroyDelegate);
    static auto ConstructDedicatedServerUrlContext = NativeFn<void (*)(FDedicatedServerUrlContext*, FNativeDelegate*)>(Native::Quests::ConstructDedicatedServerUrlContext);
    static auto DestroyUrlContext = NativeFn<void (*)(FDedicatedServerUrlContext*)>(Native::Quests::DestroyUrlContext);

    if (!AllocateDelegateInstance || !ConstructQuestManagerDelegateInstance || !DestroyDelegate || !ConstructDedicatedServerUrlContext || !DestroyUrlContext)
    {
        static bool bLogged = false;

        if (!bLogged)
            printf("[Fracture] Quest MCP calls skipped (23.10 delegate/url context offsets not set in Offsets/Quests.h)\n");

        bLogged = true;
        return false;
    }

    FNativeDelegate OnCompleteDelegate{};

    if (auto Instance = AllocateDelegateInstance(40, &OnCompleteDelegate))
    {
        ConstructQuestManagerDelegateInstance(Instance, QuestManager);
        *(void**)(Instance + 32) = (void*)OnComplete;
    }

    ConstructDedicatedServerUrlContext(Context, &OnCompleteDelegate);
    DestroyDelegate(&OnCompleteDelegate);

    auto Flags = Function->FunctionFlags;
    Function->FunctionFlags |= 0x400;
    Profile->ProcessEvent(Function, Parms);
    Function->FunctionFlags = Flags;

    DestroyUrlContext(Context);
    return true;
}

static void HandleQuestUpdate(UFortQuestManager* QuestManager, uint8* Result, int32 SaveId)
{
    static auto HandleQuestUpdateInternal = NativeFn<void (*)(UFortQuestManager*, uint8*, int32)>(Native::Quests::HandleQuestUpdate);

    if (HandleQuestUpdateInternal)
        HandleQuestUpdateInternal(QuestManager, Result, SaveId);
}

static FFortQuestSaveRequest* ProcessPendingStatEvents(UFortQuestManager* QuestManager)
{
    static auto ProcessPendingStatEventsInternal = NativeFn<FFortQuestSaveRequest* (*)(UFortQuestManager*)>(Native::Quests::ProcessPendingStatEvents);

    return ProcessPendingStatEventsInternal ? ProcessPendingStatEventsInternal(QuestManager) : nullptr;
}

static void OnUpdateQuestsComplete(UFortQuestManager* QuestManager, uint8* Result)
{
    auto It = FlushStates.find(QuestManager);

    if (It == FlushStates.end())
        return;

    auto& State = It->second;

    HandleQuestUpdate(QuestManager, Result, State.UpdateSaveId);
    State.UpdateSaveId = -1;
    State.bUpdateInFlight = false;

    ReapplyPendingChanges(QuestManager);

    if (Result[0] && QuestManager->PendingChanges.Num() > 0)
        ScheduleFlush(QuestManager);
}

static void OnEndBattleRoyaleGameComplete(UFortQuestManager* QuestManager, uint8* Result)
{
    auto It = FlushStates.find(QuestManager);

    if (It == FlushStates.end())
        return;

    auto& State = It->second;

    HandleQuestUpdate(QuestManager, Result, State.EndSaveId);
    State.EndSaveId = -1;
    State.bEndInFlight = false;

    if (QuestManager->PendingChanges.Num() > 0)
        ScheduleFlush(QuestManager);

    auto PlayerController = GetPlayerController(QuestManager);
    auto Profile = GetBoundProfile(QuestManager);

    if (Result[0] && PlayerController && PlayerController->XPComponent && Profile)
        PlayerController->XPComponent->HasBRMatchReportCompletedProfileVer = Profile->ProfileRevision;
}

static void SendUpdateQuests(UFortQuestManager* QuestManager, FQuestManagerFlushState& State)
{
    static auto UpdateQuests = FindFunction(UFortMcpProfileSubgame::StaticClass(), "UpdateQuests");

    auto Profile = GetBoundProfile(QuestManager);

    if (!Profile || !UpdateQuests)
        return;

    auto SaveRequest = ProcessPendingStatEvents(QuestManager);

    if (!SaveRequest)
        return;

    Params::FortMcpProfileSubgame_UpdateQuests Parms{};
    Parms.Advance = SaveRequest->Changes;

    State.UpdateSaveId = SaveRequest->SaveId;
    State.bUpdateInFlight = true;

    if (!CallMcpOperation(QuestManager, Profile, UpdateQuests, &Parms, &Parms.Context, OnUpdateQuestsComplete))
    {
        State.UpdateSaveId = -1;
        State.bUpdateInFlight = false;
    }
}

static std::wstring CurrentMatchId;

static std::wstring GetMatchId()
{
    if (!CurrentMatchId.empty())
        return CurrentMatchId;

    auto GameState = (AFortGameState*)UWorld::GetWorld()->GameState;

    if (GameState && GameState->GameSessionId.Num() > 1)
        CurrentMatchId = GameState->GameSessionId.ToWString();
    else
    {
        auto GuidString = UKismetGuidLibrary::Conv_GuidToString(UKismetGuidLibrary::NewGuid());
        CurrentMatchId = GuidString.ToWString();
        GuidString.Free();
    }

    return CurrentMatchId;
}

static void OnAthenaRewardResult(AFortPlayerControllerAthena* PlayerController, const FAthenaRewardResult& Result)
{
    PlayerController->ClientSendEndBattleRoyaleMatchForPlayer(true, Result);
}

static void SendEndBattleRoyaleGame(UFortQuestManager* QuestManager, FQuestManagerFlushState& State)
{
    static auto EndBattleRoyaleGameV2 = FindFunction(UFortMcpProfileAthena::StaticClass(), "EndBattleRoyaleGameV2");
    static auto AddUObject = NativeFn<void (*)(void*, uint64*, UObject*, void (*)(AFortPlayerControllerAthena*, const FAthenaRewardResult&))>(Native::Quests::AddUObject);

    auto PlayerController = GetPlayerController(QuestManager);
    auto Profile = GetBoundProfile(QuestManager);

    State.bEnded = true;

    if (!PlayerController || !Profile || !EndBattleRoyaleGameV2)
        return;

    State.NextFlushTime = -1.0;
    State.bEndInFlight = true;

    auto SaveRequest = ProcessPendingStatEvents(QuestManager);
    auto Playlist = GetCurrentPlaylist();
    auto RawPlaylistName = Playlist ? Playlist->PlaylistName.ToString() : std::string();
    auto PlaylistName = std::wstring(RawPlaylistName.begin(), RawPlaylistName.end());
    auto MatchId = GetMatchId();

    Params::FortMcpProfileAthena_EndBattleRoyaleGameV2 Parms{};

    if (SaveRequest)
    {
        Parms.Advance = SaveRequest->Changes;
        State.EndSaveId = SaveRequest->SaveId;
    }

    Parms.PlaylistId = FString(PlaylistName.c_str());
    Parms.MatchStats.MatchID = FString(MatchId.c_str());
    Parms.TotalXPAccum = PlayerController->XPComponent ? PlayerController->XPComponent->TotalXpEarned : 0;

    if (auto VictoryCrowns = (UFortControllerComponent_VictoryCrowns*)PlayerController->GetComponentByClass(UFortControllerComponent_VictoryCrowns::StaticClass()))
        Parms.VictoryCrownData = VictoryCrowns->VictoryCrownAccountData;

    if constexpr (Member::Quests::McpProfile_OnAthenaRewardResult != 0)
    {
        uint64 RewardResultHandle = 0;

        if (AddUObject)
            AddUObject((uint8*)Profile + Member::Quests::McpProfile_OnAthenaRewardResult, &RewardResultHandle, PlayerController, OnAthenaRewardResult);
    }

    if (!CallMcpOperation(QuestManager, Profile, EndBattleRoyaleGameV2, &Parms, &Parms.Context, OnEndBattleRoyaleGameComplete))
    {
        State.EndSaveId = -1;
        State.bEndInFlight = false;
    }

    Parms.PlaylistId.Free();
    Parms.MatchStats.MatchID.Free();
}

void SendRequestedMatchReports(double Now)
{
    std::vector<UFortQuestManager*> QuestManagers;

    for (auto& [QuestManager, State] : FlushStates)
    {
        if (State.bEndRequested && !State.bEnded && State.QuestManager.IsValid() && (Now < 0.0 || Now > State.EndRequestTime))
            QuestManagers.push_back(QuestManager);
    }

    for (auto QuestManager : QuestManagers)
        SendEndBattleRoyaleGame(QuestManager, FlushStates[QuestManager]);
}

void EndBattleRoyaleGame(AFortPlayerControllerAthena* PlayerController)
{
    RecordMatchResult(PlayerController);

    static auto EndBattleRoyaleGameV2 = FindFunction(UFortMcpProfileAthena::StaticClass(), "EndBattleRoyaleGameV2");

    auto QuestManager = PlayerController ? PlayerController->GetQuestManager(ESubGame::Athena) : nullptr;

    if (!QuestManager || GetFlushState(QuestManager).bEndRequested)
        return;

    auto Profile = GetBoundProfile(QuestManager);

    if (!Profile || !Profile->IsA(UFortMcpProfileAthena::StaticClass()) || !EndBattleRoyaleGameV2)
        return;

    LinkQuestManagerController(QuestManager, PlayerController);
    GrantVictoryCrownAwards(PlayerController);

    auto& State = GetFlushState(QuestManager);
    State.bEndRequested = true;
    State.EndRequestTime = UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
}

void SendPlacementUpdate(AFortPlayerControllerAthena* Eliminator)
{
    auto GameMode = (AFortGameModeAthena*)UWorld::GetWorld()->AuthorityGameMode;

    for (auto PlayerController : GameMode->AlivePlayers)
    {
        if (PlayerController)
            SendStatEvent(PlayerController->GetQuestManager(ESubGame::Athena), PlayerController, EFortQuestObjectiveStatEvent::PlacementUpdate, 1, true, PlayerController == Eliminator ? PlayerController : nullptr);
    }
}

static void BindScriptDelegate(TArray<FScriptDelegate>& InvocationList, UObject* Object, FName FunctionName)
{
    for (auto& Delegate : InvocationList)
    {
        if (Delegate.Object.Get() == Object && Delegate.FunctionName == FunctionName)
            return;
    }

    FScriptDelegate Delegate{};
    Delegate.Object = FWeakObjectPtr(Object);
    Delegate.FunctionName = FunctionName;
    InvocationList.Add(Delegate);
}

void RegisterWithQuestManager(AFortPlayerControllerAthena* PlayerController)
{
    static auto OnXPEvent = FName(L"OnXPEvent");
    static auto OnXpUpdated = FName(L"OnXpUpdated");

    auto XPComponent = PlayerController->XPComponent;
    auto QuestManager = PlayerController->GetQuestManager(ESubGame::Athena);

    if (!XPComponent)
        return;

    LinkQuestManagerController(QuestManager, PlayerController);

    for (int32 i = 0; QuestManager && i < QuestManager->Components.Num(); i++)
    {
        auto Component = QuestManager->Components[i];

        if (Component && Component->IsA(UFortQuestManagerComponent_Athena::StaticClass()))
        {
            if constexpr (Member::Quests::QuestManagerComponentAthena_OnXPEvent != 0 && Member::Quests::QuestManagerComponentAthena_OnXpUpdated != 0)
            {
                BindScriptDelegate(*(TArray<FScriptDelegate>*)(__int64(Component) + Member::Quests::QuestManagerComponentAthena_OnXPEvent), XPComponent, OnXPEvent);
                BindScriptDelegate(*(TArray<FScriptDelegate>*)(__int64(Component) + Member::Quests::QuestManagerComponentAthena_OnXpUpdated), XPComponent, OnXpUpdated);
            }

            break;
        }
    }

    XPComponent->bRegisteredWithQuestManager = true;
    XPComponent->OnRep_bRegisteredWithQuestManager();
}

void SendStatEvent(UFortQuestManager* QuestManager, AActor* PlayerController, EFortQuestObjectiveStatEvent StatEvent, int32 Count, bool bAllowQueueStatEvent, UObject* TargetObject, FGameplayTagContainer TargetTags,
                   FGameplayTagContainer AdditionalSourceTags)
{
    static auto SendStatEventWithTags = NativeFn<void (*)(UFortQuestManager*, EFortQuestObjectiveStatEvent, UObject*, FGameplayTagContainer*, FGameplayTagContainer*, FGameplayTagContainer*, int32)>(Native::Quests::SendStatEventWithTags);

    if (!bAllowQueueStatEvent || !QuestManager)
        return;

    if (PlayerController && PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()))
        LinkQuestManagerController(QuestManager, (AFortPlayerControllerAthena*)PlayerController);

    if (!SendStatEventWithTags)
    {
        // UFunction fallback: these resolve the source/context tags themselves and queue through the game's own path.
        if (StatEvent == EFortQuestObjectiveStatEvent::ComplexCustom)
            QuestManager->SendComplexCustomStatEvent(TargetObject, AdditionalSourceTags, TargetTags, Count);
        else
            QuestManager->SendCustomStatEventWithTags(StatEvent, AdditionalSourceTags, TargetTags, Count);

        return;
    }

    FGameplayTagContainer SourceTags{};
    FGameplayTagContainer ContextTags{};

    QuestManager->GetSourceAndContextTags(&SourceTags, &ContextTags);
    SourceTags.AppendTags(AdditionalSourceTags);

    SendStatEventWithTags(QuestManager, StatEvent, TargetObject, &TargetTags, &SourceTags, &ContextTags, Count);

    FreeGameplayTags(SourceTags);
    FreeGameplayTags(ContextTags);
}

static void QueueStatEvent(UFortQuestManager* QuestManager, EFortQuestObjectiveStatEvent InType, UObject* InTargetObject, FGameplayTagContainer* InTargetTags, FGameplayTagContainer* InSourceTags,
                           FGameplayTagContainer* InContextTags, FDataTableRowHandle* InObjectiveStat, FName InObjectiveBackendName, int32 InCount)
{
    static auto BroadcastStatEvent = NativeFn<void (*)(void*, FFortQuestStatEvent*, void*)>(Native::Quests::BroadcastStatEvent);

    auto PlayerController = GetPlayerController(QuestManager);

    if (!PlayerController)
        return;

    if (auto Playlist = GetCurrentPlaylist())
        InContextTags->AppendTags(Playlist->GameplayTagContainer);

    FDataTableRowHandle EmptyObjectiveStat{};
    FGuid EventId{};
    alignas(16) uint8 EventStorage[sizeof(FFortQuestStatEvent)];

    auto Event = ConstructStatEvent((FFortQuestStatEvent*)EventStorage, InType, InTargetObject, InTargetTags, InSourceTags, InContextTags, InObjectiveStat ? InObjectiveStat : &EmptyObjectiveStat,
                                    InObjectiveBackendName, InCount, &EventId);

    if constexpr (Member::Quests::QuestManager_OnStatEvent != 0)
    {
        if (BroadcastStatEvent)
            BroadcastStatEvent((void*)(__int64(QuestManager) + Member::Quests::QuestManager_OnStatEvent), Event, nullptr);
    }

    ProcessStatEvent(QuestManager, PlayerController, Event, InTargetObject, nullptr, nullptr);

    DestroyStatEvent(Event);
}

static double TimeElapsedCountedUntil = -1.0;

static void SendTimeElapsed(double Now)
{
    if (TimeElapsedCountedUntil < 0.0 || Now < TimeElapsedCountedUntil)
    {
        TimeElapsedCountedUntil = Now;
        return;
    }

    auto Seconds = (int32)(Now - TimeElapsedCountedUntil);

    if (Seconds <= 0)
        return;

    TimeElapsedCountedUntil += Seconds;

    auto World = UWorld::GetWorld();
    auto GameMode = (AFortGameModeAthena*)World->AuthorityGameMode;
    auto GameState = (AFortGameStateAthena*)World->GameState;

    if (!GameMode || !GameMode->IsA(AFortGameModeAthena::StaticClass()) || !GameState || GameState->GamePhase < EAthenaGamePhase::Aircraft || GameState->GamePhase >= EAthenaGamePhase::EndGame)
        return;

    for (auto PlayerController : GameMode->AlivePlayers)
    {
        if (PlayerController)
            SendStatEvent(PlayerController->GetQuestManager(ESubGame::Athena), PlayerController, EFortQuestObjectiveStatEvent::TimeElapsed, Seconds, true);
    }
}

void UFortQuestManager__PostLoad()
{
    Hook(ImageBase + Native::Quests::QueueStatEvent, QueueStatEvent);

    UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), L"fort.DisablePartialQS1InNonCampaign 0", nullptr);

    if (auto DisablePartialQS1InNonCampaign = ReadGlobal<uint8*>(Native::Quests::DisablePartialQS1InNonCampaign, nullptr))
        *DisablePartialQS1InNonCampaign = 0;

    Hook(ImageBase + Native::Quests::BroadcastVerbMessage, BroadcastVerbMessage, BroadcastVerbMessageOG);
}

void UFortQuestManager__Tick()
{
    auto World = UWorld::GetWorld();

    if (!World)
        return;

    auto Now = UGameplayStatics::GetTimeSeconds(World);

    SendTimeElapsed(Now);
    SendRequestedMatchReports(Now);

    for (auto It = FlushStates.begin(); It != FlushStates.end();)
    {
        auto& State = It->second;

        if (!State.QuestManager.IsValid())
        {
            It = FlushStates.erase(It);
            continue;
        }

        if ((State.bEnded || !State.bEndRequested) && !State.bEndInFlight && !State.bUpdateInFlight && State.NextFlushTime >= 0.0 && Now >= State.NextFlushTime)
        {
            State.NextFlushTime = -1.0;
            SendUpdateQuests(It->first, State);
        }

        ++It;
    }
}
