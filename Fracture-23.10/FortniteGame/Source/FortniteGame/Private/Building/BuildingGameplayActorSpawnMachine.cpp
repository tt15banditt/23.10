#include "pch.h"
#include "Shared.h"

INIT_MODULE(ABuildingGameplayActorSpawnMachine);
INIT_TICKER(ABuildingGameplayActorSpawnMachine);

static void (*SetSpawnMachineStateOG)(ABuildingGameplayActorSpawnMachine*, ESpawnMachineState);
static void (*SetSpawnMachineStateExecOG)(UObject*, FFrame&, void*);
static UFunction* SetSpawnMachineStateFn = nullptr;

static std::vector<std::pair<TWeakObjectPtr<ABuildingGameplayActorSpawnMachine>, float>> PendingResurrections;

// 23.10 SDK has no FFastArraySerializer helpers; IDCounter / CachedNumItems sit in the Pad_ around ArrayReplicationKey (UE 5.1 layout)
static void MarkItemDirty(FFastArraySerializer& Array, FFastArraySerializerItem& Item)
{
    auto Base = (uint8*)&Array;
    auto& IDCounter = *(int32*)(Base + 0x50);

    if (Item.ReplicationID == -1)
    {
        Item.ReplicationID = ++IDCounter;

        if (IDCounter == -1)
            IDCounter++;
    }

    Item.ReplicationKey++;
    Array.ArrayReplicationKey++;
    *(int32*)(Base + 0xF8) = -1;
    *(int32*)(Base + 0xFC) = -1;
}

static void CallSetSpawnMachineStateOG(ABuildingGameplayActorSpawnMachine* SpawnMachine, ESpawnMachineState NewState)
{
    if (SetSpawnMachineStateOG)
        return SetSpawnMachineStateOG(SpawnMachine, NewState);

    if (!SetSpawnMachineStateFn || !SetSpawnMachineStateExecOG)
        return;

    auto Detour = SetSpawnMachineStateFn->ExecFunction;
    SetSpawnMachineStateFn->ExecFunction = (UFunction::FNativeFuncPtr)SetSpawnMachineStateExecOG;
    SpawnMachine->SetSpawnMachineState(NewState);
    SetSpawnMachineStateFn->ExecFunction = Detour;
}

static FSpawnMachineRepData* GetSpawnMachineRepData(UFortGameStateComponent_Reboot* RebootComponent, ABuildingGameplayActorSpawnMachine* SpawnMachine)
{
    for (auto& RepData : RebootComponent->SpawnMachineRepData.SpawnMachineRepDataArray)
    {
        if (RepData.SpawnMachineRepDataHandle == SpawnMachine->HandleIntoGameState)
            return &RepData;
    }

    return nullptr;
}

static void SetSpawnMachineState(ABuildingGameplayActorSpawnMachine* SpawnMachine, ESpawnMachineState NewState)
{
    static auto HandleIntoGameStateName = FName(L"HandleIntoGameState");

    auto GameState = UWorld::GetWorld()->GameState;
    auto RebootComponent = SpawnMachine->Role == ENetRole::ROLE_Authority && GameState ? (UFortGameStateComponent_Reboot*)GameState->GetComponentByClass(UFortGameStateComponent_Reboot::StaticClass()) : nullptr;

    if (!RebootComponent)
        return CallSetSpawnMachineStateOG(SpawnMachine, NewState);

    auto& SpawnMachineRepData = RebootComponent->SpawnMachineRepData;

    if (!GetSpawnMachineRepData(RebootComponent, SpawnMachine))
    {
        FSpawnMachineRepData RepData{};

        RepData.ReplicationID = -1;
        RepData.ReplicationKey = -1;
        RepData.MostRecentArrayReplicationKey = -1;
        RepData.Location = SpawnMachine->K2_GetActorLocation();
        RepData.SpawnMachineRepDataHandle = SpawnMachineRepData.SpawnMachineRepDataArray.Num() + 1;
        RepData.EnabledConfig.bAllowAnyClass = true;
        RepData.EnabledConfig.bIsEnabled = true;

        SpawnMachineRepData.SpawnMachineRepDataArray.Add(RepData);

        SpawnMachine->HandleIntoGameState = RepData.SpawnMachineRepDataHandle;
        UNetPushModelHelpers::MarkPropertyDirty(SpawnMachine, HandleIntoGameStateName);
    }

    if (NewState == ESpawnMachineState::BeingUsed && !SpawnMachine->ResurrectLocation)
    {
        auto ResurrectLocation = SpawnMachine->K2_GetActorLocation();
        ResurrectLocation.Z += SpawnMachine->ResurrectionHeightOffset.Evaluate();

        SpawnMachine->ResurrectLocation = SpawnActor<AFortPlayerStart>(ResurrectLocation, {}, SpawnMachine);
    }

    CallSetSpawnMachineStateOG(SpawnMachine, NewState);

    auto RepData = GetSpawnMachineRepData(RebootComponent, SpawnMachine);

    if (!RepData)
        return;

    RepData->SpawnMachineState = SpawnMachine->SpawnMachineState;

    if (RepData->SpawnMachineState == ESpawnMachineState::OnCooldown)
    {
        RepData->SpawnMachineCooldownStartTime = (float)GameState->GetServerWorldTimeSeconds();
        RepData->SpawnMachineCooldownEndTime = RepData->SpawnMachineCooldownStartTime + SpawnMachine->GetCooldownLength();
    }

    MarkItemDirty(SpawnMachineRepData, *RepData);
}

static void SetSpawnMachineStateExec(UObject* Context, FFrame& Stack, void* Ret)
{
    ESpawnMachineState NewState{};
    Stack.StepCompiledIn(&NewState);
    Stack.IncrementCode();

    SetSpawnMachineState((ABuildingGameplayActorSpawnMachine*)Context, NewState);
}

static AFortPlayerControllerAthena* GetTeamPlayerController(APlayerState* Player, uint8 TeamIndex)
{
    auto PlayerState = (AFortPlayerStateAthena*)Player;

    if (!PlayerState || !PlayerState->IsA(AFortPlayerStateAthena::StaticClass()) || PlayerState->TeamIndex != TeamIndex || !PlayerState->Owner || !PlayerState->Owner->IsA(AFortPlayerControllerAthena::StaticClass()))
        return nullptr;

    return (AFortPlayerControllerAthena*)PlayerState->Owner;
}

static void ResurrectNextPlayer(ABuildingGameplayActorSpawnMachine* SpawnMachine)
{
    static auto AddToAlivePlayers = NativeFn<void (*)(AFortGameModeAthena*, AFortPlayerControllerAthena*)>(Native::World::AddToAlivePlayers);
    static auto SetResurrectingNow = NativeFn<void (*)(UAthenaResurrectionComponent*, bool, bool)>(Native::World::SetResurrectingNow);
    static auto RemovePlayerIdForResurrection = NativeFn<void (*)(UAthenaResurrectionComponent*, const FUniqueNetIdRepl&)>(Native::World::RemovePlayerIdForResurrection);
    static auto RemoveAll = NativeFn<void (*)(void*, UObject*)>(Native::World::MulticastDelegateRemoveAll);
    static auto EndSpectating = NativeFn<void (*)(AFortPlayerStateZone*)>(Native::World::EndSpectating);

    auto GameMode = (AFortGameModeAthena*)UWorld::GetWorld()->AuthorityGameMode;
    auto GameState = (AFortGameStateAthena*)GameMode->GameState;
    AFortPlayerControllerAthena* ResurrectedPlayer = nullptr;
    bool bHasNextPlayer = false;

    for (auto& Player : GameState->PlayerArray)
    {
        auto PlayerController = GetTeamPlayerController(Player, SpawnMachine->ActiveTeam);

        if (!PlayerController || !((AFortPlayerStateAthena*)Player)->bResurrectingNow || !PlayerController->ResurrectionComponent || PlayerController->ResurrectionComponent->ResurrectionLocation.Get() != SpawnMachine->ResurrectLocation)
            continue;

        if (ResurrectedPlayer)
        {
            bHasNextPlayer = true;
            break;
        }

        ResurrectedPlayer = PlayerController;
    }

    if (ResurrectedPlayer)
    {
        if (ResurrectedPlayer->Pawn)
            ResurrectedPlayer->UnPossess();

        GameMode->RestartPlayer(ResurrectedPlayer);

        auto PlayerPawn = ResurrectedPlayer->Pawn && ResurrectedPlayer->Pawn->IsA(AFortPlayerPawn::StaticClass()) ? (AFortPlayerPawn*)ResurrectedPlayer->Pawn : nullptr;

        if (PlayerPawn)
        {
            auto PlayerState = (AFortPlayerStateAthena*)ResurrectedPlayer->PlayerState;

            if constexpr (Member::World::PlayerController_RespawnTimerHandle != 0)
                UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(ResurrectedPlayer, *(FTimerHandle*)(uint64(ResurrectedPlayer) + Member::World::PlayerController_RespawnTimerHandle));

            if (EndSpectating)
                EndSpectating(PlayerState);

            memset((PBYTE)&PlayerState->DeathInfo, 0, sizeof(FDeathInfo));
            PlayerState->DeathInfo.DeathCause = EDeathCause::Unspecified;
            PlayerState->DeathInfo.DeathClassSlot = (uint8)-1;
            PlayerState->OnRep_DeathInfo();
            PlayerState->RebootCounter++;

            if (AddToAlivePlayers)
                AddToAlivePlayers(GameMode, ResurrectedPlayer);

            SpawnMachine->OnPlayerPawnResurrected(PlayerPawn);
        }
        else if (SetResurrectingNow)
            SetResurrectingNow(ResurrectedPlayer->ResurrectionComponent, false, false);

        for (auto& Player : GameState->PlayerArray)
        {
            auto TeamController = GetTeamPlayerController(Player, SpawnMachine->ActiveTeam);

            if (TeamController && TeamController->ResurrectionComponent && RemovePlayerIdForResurrection)
                RemovePlayerIdForResurrection(TeamController->ResurrectionComponent, ResurrectedPlayer->PlayerState->UniqueId);
        }
    }

    if (bHasNextPlayer)
    {
        PendingResurrections.push_back({ SpawnMachine, (float)UGameplayStatics::GetTimeSeconds(SpawnMachine) + SpawnMachine->ResurrectionNextPlayerDelay.Evaluate() });
        return;
    }

    if constexpr (Member::World::GameMode_SpawnMachineDelegate != 0)
    {
        if (RemoveAll)
            RemoveAll((uint8*)GameMode + Member::World::GameMode_SpawnMachineDelegate, SpawnMachine);
    }

    SpawnMachine->OnResurrectionCompleted();
}

void ABuildingGameplayActorSpawnMachine__Init()
{
    Hook(ImageBase + Native::World::SetSpawnMachineState, SetSpawnMachineState, SetSpawnMachineStateOG);
    Rel32Hook(ImageBase + Native::World::ResurrectNextPlayerCall + 3, ResurrectNextPlayer);

    // 23.10: without the native, catch the BlueprintCallable path (the reboot van blueprint drives the state)
    if constexpr (Native::World::SetSpawnMachineState == 0)
    {
        SetSpawnMachineStateFn = FindFunction(ABuildingGameplayActorSpawnMachine::StaticClass(), "SetSpawnMachineState");
        ExecHook(SetSpawnMachineStateFn, SetSpawnMachineStateExec, SetSpawnMachineStateExecOG);
    }
}

void ABuildingGameplayActorSpawnMachine__Tick()
{
    if (PendingResurrections.empty())
        return;

    auto Time = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
    std::vector<ABuildingGameplayActorSpawnMachine*> SpawnMachines;

    std::erase_if(PendingResurrections,
                  [&](auto& PendingResurrection)
                  {
                      auto SpawnMachine = PendingResurrection.first.Get();

                      if (SpawnMachine && Time < PendingResurrection.second)
                          return false;

                      if (SpawnMachine && SpawnMachine->SpawnMachineState == ESpawnMachineState::Active)
                          SpawnMachines.push_back(SpawnMachine);

                      return true;
                  });

    for (auto SpawnMachine : SpawnMachines)
        ResurrectNextPlayer(SpawnMachine);
}
