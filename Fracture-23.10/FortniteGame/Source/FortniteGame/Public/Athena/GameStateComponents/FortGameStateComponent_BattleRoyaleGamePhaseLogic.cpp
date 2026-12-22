#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/GameStateComponents/FortGameStateComponent_BattleRoyaleGamePhaseLogic.h"
#include "FortniteGame/Source/FortniteAI/Public/Athena/AI/Systems/AthenaAIServicePlayerBots.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/ControllerComponents/FortControllerComponent_TournamentStatsTracker.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortGameModeAthena.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortPlayerControllerAthena.h"
#include "FortniteGame/Source/FortniteGame/Public/Quests/FortQuestManager.h"

// 23.10: UFortGameStateComponent_BattleRoyaleGamePhaseLogic does not exist; the phase state lives on AFortGameStateAthena
// (GamePhase, GamePhaseStep, warmup/safe-zone times, Aircrafts, SafeZoneIndicator) and AFortGameModeAthena (SafeZoneIndicatorClass,
// SafeZoneLocations, storm cap curves). The module names are kept so the init order matches 32.11.
INIT_MODULE(UFortGameStateComponent_BattleRoyaleGamePhaseLogic);
INIT_TICKER(UFortGameStateComponent_BattleRoyaleGamePhaseLogic);

TArray<FVector> SafeZoneLocations;

static std::vector<FFortSafeZonePhaseInfo> SafeZonePhases;

static AFortGameModeAthena* GetGameMode()
{
    auto World = UWorld::GetWorld();
    auto GameMode = World ? World->AuthorityGameMode : nullptr;

    return GameMode && GameMode->IsA(AFortGameModeAthena::StaticClass()) ? (AFortGameModeAthena*)GameMode : nullptr;
}

static AFortGameStateAthena* GetGameState()
{
    auto World = UWorld::GetWorld();
    auto GameState = World ? World->GameState : nullptr;

    return GameState && GameState->IsA(AFortGameStateAthena::StaticClass()) ? (AFortGameStateAthena*)GameState : nullptr;
}

static UAthenaAIServicePlayerBots* GetPlayerBotsService()
{
    static auto GetService = NativeFn<UAthenaAIServicePlayerBots* (*)(UWorld*)>(Native::GameMode::GetPlayerBotsService);

    if (GetService)
        return GetService(UWorld::GetWorld());

    return UAthenaAIBlueprintLibrary::GetAIServicePlayerBots(UWorld::GetWorld());
}

void SetGamePhase(AFortGameStateAthena* GameState, EAthenaGamePhase GamePhase)
{
    static auto SetGamePhaseInternal = NativeFn<void (*)(AFortGameStateAthena*, EAthenaGamePhase)>(Native::GameMode::SetGamePhase);

    if (!GameState)
        return;

    if (SetGamePhaseInternal)
        return SetGamePhaseInternal(GameState, GamePhase);

    auto OldGamePhase = GameState->GamePhase;

    GameState->GamePhase = GamePhase;
    GameState->OnRep_GamePhase(OldGamePhase);
}

void SetGamePhaseStep(AFortGameStateAthena* GameState, EAthenaGamePhaseStep GamePhaseStep)
{
    static auto BroadcastGamePhaseStepUpdatedEvent = NativeFn<void (*)(const UClass*, UObject*, EAthenaGamePhaseStep*, UObject*)>(Native::GameMode::BroadcastGamePhaseStepUpdatedEvent);

    if (!GameState)
        return;

    auto OldGamePhaseStep = GameState->GamePhaseStep;

    GameState->GamePhaseStep = GamePhaseStep;

    if (OldGamePhaseStep == GamePhaseStep)
        return;

    if (BroadcastGamePhaseStepUpdatedEvent)
        return BroadcastGamePhaseStepUpdatedEvent(AFortGameState::StaticClass(), GameState, &GamePhaseStep, GameState);

    // 23.10: listeners (game mode, mutators, AI system) bind to AFortGameStateAthena::GamePhaseStepChanged
    TScriptInterface<IFortSafeZoneInterface> SafeZoneInterface{};
    SafeZoneInterface.ObjectPointer = GameState;
    SafeZoneInterface.InterfacePointer = GameState->GetInterface(IFortSafeZoneInterface::StaticClass());

    GameState->GamePhaseStepChanged.Process(SafeZoneInterface, GamePhaseStep);
}

static void SetSafeZoneState(AFortSafeZoneIndicator* SafeZoneIndicator, EFortSafeZoneState SafeZoneState)
{
    static auto SetSafeZoneStateInternal = NativeFn<void (*)(AFortSafeZoneIndicator*, EFortSafeZoneState)>(Native::GameMode::SetSafeZoneState);

    if (SetSafeZoneStateInternal)
        return SetSafeZoneStateInternal(SafeZoneIndicator, SafeZoneState);

    SafeZoneIndicator->OnSafeZoneStateChange(SafeZoneState, false);
    SafeZoneIndicator->SafezoneStateChangedDelegate.Process(SafeZoneIndicator, SafeZoneState);
}

static void PlaceBotsInAircraft(AFortGameStateAthena* GameState)
{
    // Once per aircraft: the bot service tick boards them too when the game itself started the bus
    if (auto Service = GetPlayerBotsService())
        BoardPlayerBots(Service, GameState);
}

void StartAircraftPhase(AFortGameStateAthena* GameState)
{
    static auto Reset = NativeFn<void (*)(AFortPlayerControllerAthena*)>(Native::GameMode::ResetPlayerController);

    if (!GameState || GameState->GamePhase >= EAthenaGamePhase::Aircraft)
        return;

    auto Time = UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());

    auto GameMode = GetGameMode();

    if (!GameMode)
        return;

    auto Playlist = (UFortPlaylistAthena*)GameState->CurrentPlaylistInfo.BasePlaylist;

    SetConsoleTitleA("Fracture 23.10 | Match started");

    if constexpr (Member::GameMode::GameMode_bAllowJoinInProgress != 0)
    {
        if (Playlist && Playlist->bAllowJoinInProgress)
            *(bool*)(__int64(GameMode) + Member::GameMode::GameMode_bAllowJoinInProgress) = false;
    }

    if (bSkipAircraft)
    {
        SetGamePhase(GameState, EAthenaGamePhase::SafeZones);
        SetGamePhaseStep(GameState, EAthenaGamePhaseStep::StormForming);
        TournamentMatchStarted(GameMode);

        return;
    }

    AFortAthenaAircraft* Aircraft = nullptr;

    if (GameState->MapInfo && GameState->MapInfo->FlightInfos.Num() > 0)
    {
        auto& FlightInfo = GameState->MapInfo->FlightInfos[0];

        if (bLateGame)
            GameState->DefaultParachuteDeployTraceForGroundDistance = 2500.f;

        if (!GameState->MapInfo->AircraftClass.Get())
            return;

        Aircraft = AFortAthenaAircraft::SpawnAircraft(UWorld::GetWorld(), GameState->MapInfo->AircraftClass.Get(), FlightInfo);

        if (!Aircraft)
            return;

        Aircraft->FlightElapsedTime = 0;
        Aircraft->DropStartTime = (float)Time + FlightInfo.TimeTillDropStart;
        Aircraft->DropEndTime = (float)Time + FlightInfo.TimeTillDropEnd;
        Aircraft->FlightStartTime = (float)Time;
        Aircraft->FlightEndTime = (float)Time + FlightInfo.TimeTillFlightEnd;
        Aircraft->ReplicatedFlightTimestamp = (float)Time;
        GameState->bAircraftIsLocked = true;

        for (auto& Player : GameMode->AlivePlayers)
        {
            auto Pawn = (AFortPlayerPawnAthena*)Player->Pawn;

            if (Pawn)
            {
                if (Pawn->Role == ENetRole::ROLE_Authority && Pawn->bIsInAnyStorm)
                {
                    Pawn->bIsInAnyStorm = false;
                    Pawn->OnRep_IsInAnyStorm();
                }

                Pawn->bIsInsideSafeZone = true;
                Pawn->OnRep_IsInsideSafeZone();
                Pawn->OnEnteredAircraft.Process();
            }

            Player->ClientActivateSlot(EFortQuickBars(0), 0, 0.f, true, true);

            if (Pawn)
                Pawn->K2_DestroyActor();

            if (Reset)
                Reset(Player);

            Player->ClientGotoState(FName(L"Spectating"));
        }

        GameMode->Aircrafts.Add(Aircraft);
        GameState->Aircrafts.Add(Aircraft);
        GameState->OnRep_Aircraft();
    }

    SetGamePhase(GameState, EAthenaGamePhase::Aircraft);
    SetGamePhaseStep(GameState, EAthenaGamePhaseStep::BusLocked);

    // 23.10: without the PlacePlayersInAircraft hook nothing puts the players on the bus, so do it here
    if (Aircraft && Native::GameMode::PlacePlayersInAircraft == 0)
    {
        for (auto& Player : GameMode->AlivePlayers)
        {
            if (auto AircraftComponent = Player->GetAircraftComponent())
                AircraftComponent->PlacePlayerInAircraft(Aircraft, false);
        }

        PlaceBotsInAircraft(GameState);
    }

    TournamentMatchStarted(GameMode);
}

static void StartNewSafeZonePhase(AFortGameStateAthena* GameState, int NewSafeZonePhase)
{
    static auto UpdateGamePhaseStep = NativeFn<void (*)(AFortGameStateAthena*, float)>(Native::GameMode::UpdateGamePhaseStep);

    float TimeSeconds = (float)UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
    auto SafeZoneIndicator = GameState->SafeZoneIndicator;
    auto PhaseCount = (int)SafeZonePhases.size();

    if (!SafeZoneIndicator || NewSafeZonePhase < 0 || NewSafeZonePhase >= PhaseCount)
        return;

    if (NewSafeZonePhase - 1 >= 0)
    {
        auto& PreviousPhaseInfo = SafeZonePhases[NewSafeZonePhase - 1];

        (FVector&)SafeZoneIndicator->PreviousCenter = PreviousPhaseInfo.Center;
        SafeZoneIndicator->PreviousRadius = PreviousPhaseInfo.Radius;
    }

    auto& PhaseInfo = SafeZonePhases[NewSafeZonePhase];

    (FVector&)SafeZoneIndicator->NextCenter = PhaseInfo.Center;
    SafeZoneIndicator->NextRadius = PhaseInfo.Radius;
    SafeZoneIndicator->NextMegaStormGridCellThickness = PhaseInfo.MegaStormGridCellThickness;

    if (NewSafeZonePhase + 1 < PhaseCount)
    {
        auto& NextPhaseInfo = SafeZonePhases[NewSafeZonePhase + 1];

        if (SafeZoneIndicator->FutureReplicator)
        {
            (FVector&)SafeZoneIndicator->FutureReplicator->NextNextCenter = NextPhaseInfo.Center;
            SafeZoneIndicator->FutureReplicator->NextNextRadius = NextPhaseInfo.Radius;
        }

        (FVector&)SafeZoneIndicator->NextNextCenter = NextPhaseInfo.Center;
        SafeZoneIndicator->NextNextRadius = NextPhaseInfo.Radius;
        SafeZoneIndicator->NextNextMegaStormGridCellThickness = NextPhaseInfo.MegaStormGridCellThickness;
    }

    SafeZoneIndicator->SafeZoneStartShrinkTime = bLateGame && bLateGameLongZone ? 676767.f : TimeSeconds + PhaseInfo.WaitTime;
    SafeZoneIndicator->SafeZoneFinishShrinkTime = SafeZoneIndicator->SafeZoneStartShrinkTime + PhaseInfo.ShrinkTime;

    SafeZoneIndicator->CurrentDamageInfo = PhaseInfo.DamageInfo;
    SafeZoneIndicator->OnRep_CurrentDamageInfo();

    auto OldPhase = SafeZoneIndicator->CurrentPhase;
    SafeZoneIndicator->CurrentPhase = NewSafeZonePhase;
    SafeZoneIndicator->OnRep_CurrentPhase();

    SafeZoneIndicator->OnSafeZonePhaseChanged.Process();

    bool bInitial = OldPhase <= 0;

    SetSafeZoneState(SafeZoneIndicator, EFortSafeZoneState::Holding);

    if (UpdateGamePhaseStep)
        UpdateGamePhaseStep(GameState, 0.f);
    else
        SetGamePhaseStep(GameState, EAthenaGamePhaseStep::StormHolding);

    auto GameMode = GetGameMode();

    if (!bInitial && GameMode)
    {
        for (auto& PlayerController : GameMode->AlivePlayers)
            SendStatEvent(PlayerController->GetQuestManager(ESubGame::Athena), PlayerController, EFortQuestObjectiveStatEvent::StormPhase, 1, true);
    }
}

void InitializeSafeZoneLocations(AFortGameStateAthena* GameState)
{
    static auto SetSafeZoneLocations = NativeFn<void (*)(AFortGameStateAthena*, TArray<FVector>*)>(Native::GameMode::SetSafeZoneLocations);

    if (!GameState || !GameState->MapInfo)
        return;

    auto Playlist = (UFortPlaylistAthena*)GameState->CurrentPlaylistInfo.BasePlaylist;
    auto SafeZoneBlacklist = Playlist ? Playlist->SafeZoneLocationBlacklist.Get() : nullptr;

    if (!SafeZoneBlacklist)
        SafeZoneBlacklist = FindObject<UCurveTable>(L"/Game/Athena/Balance/DataTables/AthenaSafeZoneBlacklist.AthenaSafeZoneBlacklist");

    TArray<FVector4> BlacklistLocations;

    if (SafeZoneBlacklist)
    {
        for (auto& Pair : GetRowMap(SafeZoneBlacklist))
        {
            auto Row = (FSimpleCurve*)Pair.Value();

            if (!Row)
                continue;

            FVector4 Loc{};

            for (auto& Key : Row->Keys)
            {
                if (Key.Time == 0.f)
                    Loc.X = Key.Value;
                else if (Key.Time == 1.f)
                    Loc.Y = Key.Value;
                else if (Key.Time == 2.f)
                    Loc.Z = Key.Value;
                else if (Key.Time == 3.f)
                    Loc.W = Key.Value;
            }

            if (Loc.X == 0 && Loc.Y == 0 && Loc.Z == 0 && Loc.W == 0)
                continue;

            BlacklistLocations.Add(Loc);
        }
    }

    auto ZeroVector = FVector(0, 0, 0);
    auto SafeZoneCount = Playlist ? (float)Playlist->LastSafeZoneIndex : -1.f;

    if (SafeZoneCount == -1)
        SafeZoneCount = GameState->MapInfo->SafeZoneDefinition.Count.Evaluate(0.f);
    else
        SafeZoneCount++;

    auto Count = (int32)SafeZoneCount;

    if (Count <= 0)
    {
        BlacklistLocations.Free();
        return;
    }

    auto Center = GameState->MapInfo->GetMapCenter();

    SafeZoneLocations.Clear();

    for (int32 i = 0; i < Count; i++)
        SafeZoneLocations.Add(ZeroVector);

    for (int i = Count - 1; i >= 0; i--)
    {
        auto Params = GameState->MapInfo->ConstructSafeZoneLocationParams(i, Center, i == Count - 1 ? ZeroVector : SafeZoneLocations[i + 1], i == Count - 1, 0);

        SafeZoneLocations[i] = GameState->MapInfo->PickSafeZoneLocation(Params, BlacklistLocations);
    }

    BlacklistLocations.Free();

    if (SetSafeZoneLocations)
    {
        TArray<FVector> Locations;

        for (int32 i = 0; i < Count; i++)
            Locations.Add(SafeZoneLocations[i]);

        SetSafeZoneLocations(GameState, &Locations);
        Locations.Free();
        return;
    }

    // 23.10: the locations are an SDK field on the game mode
    if (auto GameMode = GetGameMode())
    {
        GameMode->SafeZoneLocations.Clear();

        for (int32 i = 0; i < Count; i++)
            GameMode->SafeZoneLocations.Add(SafeZoneLocations[i]);

        GameMode->bSafeZoneLocationsInitialized = true;
    }
}

static bool bFinishedFlight = false;
static bool bGettingReady = false;
static bool bBusUnlocked = false;
static bool bStartedForming = false;
static bool bFormedZone = false;
static bool bSafeZoneShrinking = false;

static AFortAthenaAircraft* GetActiveAircraft(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState)
{
    if (GameMode->AlivePlayers.Num() <= 0 || GameState->Aircrafts.Num() <= 0)
        return nullptr;

    return GameState->Aircrafts[0];
}

static void SetPawnInSafeZone(AFortPlayerPawn* Pawn, bool bInZone)
{
    if (Pawn->bIsInsideSafeZone != bInZone || Pawn->bIsInAnyStorm != !bInZone)
    {
        Pawn->bIsInAnyStorm = !bInZone;
        Pawn->OnRep_IsInAnyStorm();
        Pawn->bIsInsideSafeZone = bInZone;
        Pawn->OnRep_IsInsideSafeZone();
    }
}

static void UpdatePawnStormState(AFortGameModeAthena* GameMode, AFortPlayerPawn* Pawn)
{
    SetPawnInSafeZone(Pawn, GameMode->IsInCurrentSafeZone(Pawn->K2_GetActorLocation(), false));
}

static bool IsStormActive(AFortGameStateAthena* GameState)
{
    return bEnableZones && bFormedZone && GameState && GameState->GamePhase == EAthenaGamePhase::SafeZones && GameState->SafeZoneIndicator;
}

// 23.10 client build: nothing native writes bIsInsideSafeZone, and a new pawn (bus jump, respawn) starts with it false. When its
// ability system comes up (0x10A4ACC) OnRep_IsInsideSafeZone copies that into the Gameplay.InsideSafeZone tag, so GE_OutsideSafeZoneDamage
// started hurting players the moment they left the bus, long before any storm existed.
void UpdatePawnSafeZoneState(AFortPlayerPawn* Pawn)
{
    auto GameState = GetGameState();
    auto GameMode = GetGameMode();

    if (!Pawn || Pawn->bActorIsBeingDestroyed)
        return;

    if (!IsStormActive(GameState) || !GameMode)
        return SetPawnInSafeZone(Pawn, true);

    UpdatePawnStormState(GameMode, Pawn);
}

static void (*PlacePlayersInAircraftOG)(UObject*);
static void PlacePlayersInAircraft(UObject* Context)
{
    PlacePlayersInAircraftOG(Context);
    PlaceBotsInAircraft(GetGameState());
}

void UFortGameStateComponent_BattleRoyaleGamePhaseLogic__Init()
{
    Hook(ImageBase + Native::GameMode::PlacePlayersInAircraft, PlacePlayersInAircraft, PlacePlayersInAircraftOG);
}

static void FormSafeZone(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState)
{
    if (!GameState->SafeZoneIndicator && GameState->MapInfo)
    {
        auto SafeZoneIndicatorClass = GameMode->SafeZoneIndicatorClass.Get();

        if (!SafeZoneIndicatorClass)
            SafeZoneIndicatorClass = AFortSafeZoneIndicator::StaticClass();

        auto SafeZoneIndicator = SpawnActor<AFortSafeZoneIndicator>(SafeZoneIndicatorClass, FVector{});

        if (SafeZoneIndicator)
        {
            auto& SafeZoneDefinition = GameState->MapInfo->SafeZoneDefinition;
            float SafeZoneCount = SafeZoneDefinition.Count.Evaluate();

            const float TimeSeconds = (float)UGameplayStatics::GetTimeSeconds(GameState);

            SafeZonePhases.clear();

            TArray<FFortSafeZonePhaseInfo> Phases;

            for (float i = 0; i < SafeZoneCount && (int)i < SafeZoneLocations.Num(); i++)
            {
                FFortSafeZonePhaseInfo PhaseInfo{};

                PhaseInfo.Radius = SafeZoneDefinition.Radius.Evaluate(i);
                PhaseInfo.WaitTime = SafeZoneDefinition.WaitTime.Evaluate(i);
                PhaseInfo.ShrinkTime = SafeZoneDefinition.ShrinkTime.Evaluate(i);
                PhaseInfo.PlayerCap = (int)SafeZoneDefinition.PlayerCapSolo.Evaluate(i);

                UDataTableFunctionLibrary::EvaluateCurveTableRow(GameState->AthenaGameDataTable, FName(L"Default.SafeZone.Damage"), i, nullptr, &PhaseInfo.DamageInfo.Damage, FString());

                if (i == 0.f)
                    PhaseInfo.DamageInfo.Damage = 0.01f;

                PhaseInfo.DamageInfo.bPercentageBasedDamage = true;
                PhaseInfo.TimeBetweenStormCapDamage = GameMode->TimeBetweenStormCapDamage.Evaluate(i);
                PhaseInfo.StormCapDamagePerTick = GameMode->StormCapDamagePerTick.Evaluate(i);
                PhaseInfo.StormCampingIncrementTimeAfterDelay = GameMode->StormCampingIncrementTimeAfterDelay.Evaluate(i);
                PhaseInfo.StormCampingInitialDelayTime = GameMode->StormCampingInitialDelayTime.Evaluate(i);
                PhaseInfo.MegaStormGridCellThickness = (int)SafeZoneDefinition.MegaStormGridCellThickness.Evaluate(i);

                PhaseInfo.Center = SafeZoneLocations[(int)i];

                SafeZonePhases.push_back(PhaseInfo);
                Phases.Add(PhaseInfo);
            }

            // 23.10: the phase array is native-only, SetSafeZonePhases fills it
            SafeZoneIndicator->SetSafeZonePhases(Phases);
            Phases.Free();

            SafeZoneIndicator->PhaseCount = (int32)SafeZonePhases.size();
            SafeZoneIndicator->OnRep_PhaseCount();

            if (!SafeZonePhases.empty())
            {
                SafeZoneIndicator->SafeZoneStartShrinkTime = TimeSeconds + SafeZonePhases[0].WaitTime;
                SafeZoneIndicator->SafeZoneFinishShrinkTime = SafeZoneIndicator->SafeZoneStartShrinkTime + SafeZonePhases[0].ShrinkTime;
            }

            SafeZoneIndicator->CurrentPhase = 0;
            SafeZoneIndicator->OnRep_CurrentPhase();
        }

        GameMode->SafeZoneIndicator = SafeZoneIndicator;
        GameState->SafeZoneIndicator = SafeZoneIndicator;
        GameState->OnRep_SafeZoneIndicator();
    }

    StartNewSafeZonePhase(GameState, bLateGame ? GetLateGamePhase(GameState) : 1);
}

void UFortGameStateComponent_BattleRoyaleGamePhaseLogic__Tick()
{
    auto GameState = GetGameState();
    auto GameMode = GetGameMode();

    if (!GameState || !GameMode)
        return;

    auto Time = UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());

    if (!bSkipAircraft)
    {
        if (GameState->GamePhase <= EAthenaGamePhase::Warmup && !PauseWarmupMask)
        {
            if (!bGettingReady && GameState->GamePhase == EAthenaGamePhase::Warmup && GameMode->AlivePlayers.Num() > 0 && GameState->WarmupCountdownEndTime != -1 && GameState->WarmupCountdownEndTime - 10.f <= Time)
            {
                bGettingReady = true;

                SetGamePhaseStep(GameState, EAthenaGamePhaseStep::GetReady);
                return;
            }

            if (bGettingReady && GameMode->AlivePlayers.Num() > 0 && GameState->WarmupCountdownEndTime != -1 && GameState->WarmupCountdownEndTime < Time)
            {
                StartAircraftPhase(GameState);
                return;
            }
        }

        if (GameState->GamePhase == EAthenaGamePhase::Aircraft)
        {
            if (!bBusUnlocked)
            {
                auto Aircraft = GetActiveAircraft(GameMode, GameState);

                if (Aircraft && Aircraft->DropStartTime < Time)
                {
                    bBusUnlocked = true;

                    GameState->bAircraftIsLocked = false;
                    SetGamePhaseStep(GameState, EAthenaGamePhaseStep::BusFlying);
                    return;
                }
            }

            if (!bStartedForming)
            {
                auto Aircraft = GetActiveAircraft(GameMode, GameState);

                if (Aircraft && Aircraft->DropEndTime != -1 && Aircraft->DropEndTime < Time)
                {
                    bStartedForming = true;

                    for (auto& Player : GameMode->AlivePlayers)
                    {
                        if (Player->IsInAircraft())
                            Player->GetAircraftComponent()->ServerAttemptAircraftJump(FRotator{});
                    }

                    if (auto PlayerBotsService = GetPlayerBotsService())
                        ForceAllExitAircraft(PlayerBotsService);

                    GameState->SafeZonesStartTime = bLateGame ? (float)Time : (float)Time + 60.f;

                    SetGamePhase(GameState, EAthenaGamePhase::SafeZones);
                    SetGamePhaseStep(GameState, EAthenaGamePhaseStep::StormForming);
                    return;
                }
            }
        }

        if (!bFinishedFlight)
        {
            auto Aircraft = GetActiveAircraft(GameMode, GameState);

            if (Aircraft && Aircraft->FlightEndTime != -1 && Aircraft->FlightEndTime < Time)
            {
                bFinishedFlight = true;

                Aircraft->K2_DestroyActor();
                GameState->Aircrafts.Clear();
                GameMode->Aircrafts.Clear();
                GameState->OnRep_Aircraft();
                return;
            }
        }
    }
    else if (!bFinishedFlight)
    {
        bFinishedFlight = true;

        SetGamePhase(GameState, EAthenaGamePhase::SafeZones);
        SetGamePhaseStep(GameState, EAthenaGamePhaseStep::StormForming);
    }

    // No storm yet (or zones off): nobody is in it. Pawns given after the warmup would otherwise keep bIsInsideSafeZone false.
    if (!IsStormActive(GameState))
    {
        for (auto& Player : GameMode->AlivePlayers)
        {
            if (auto Pawn = Player ? Player->MyFortPawn : nullptr)
                SetPawnInSafeZone(Pawn, true);
        }
    }

    if (!bEnableZones || GameState->GamePhase != EAthenaGamePhase::SafeZones)
        return;

    if (bFinishedFlight && !bFormedZone && GameMode->AlivePlayers.Num() > 0 && GameState->SafeZonesStartTime != -1 && GameState->SafeZonesStartTime < Time)
    {
        bFormedZone = true;

        FormSafeZone(GameMode, GameState);
        return;
    }

    auto SafeZoneIndicator = GameState->SafeZoneIndicator;

    if (!bFormedZone || !SafeZoneIndicator)
        return;

    auto CurrentPhase = SafeZoneIndicator->CurrentPhase;

    if (CurrentPhase >= 0 && CurrentPhase < (int32)SafeZonePhases.size())
    {
        if (!bSafeZoneShrinking && SafeZoneIndicator->SafeZoneStartShrinkTime < Time)
        {
            bSafeZoneShrinking = true;

            SetSafeZoneState(SafeZoneIndicator, EFortSafeZoneState::Shrinking);
            SetGamePhaseStep(GameState, EAthenaGamePhaseStep::StormShrinking);
        }
        else if (SafeZoneIndicator->SafeZoneFinishShrinkTime < Time && CurrentPhase + 1 < (int32)SafeZonePhases.size())
        {
            StartNewSafeZonePhase(GameState, CurrentPhase + 1);
            bSafeZoneShrinking = false;
        }
    }

    for (auto& Player : GameMode->AlivePlayers)
    {
        if (auto Pawn = Player->MyFortPawn)
            UpdatePawnStormState(GameMode, Pawn);
    }

    TArray<AFortPlayerPawnAthena*> Pawns;
    GetAll<AFortPlayerPawnAthena>(Pawns);

    for (auto& Pawn : Pawns)
    {
        if (!Pawn || Pawn->bActorIsBeingDestroyed || !Pawn->Controller || Pawn->Controller->IsA(AFortPlayerControllerAthena::StaticClass()))
            continue;

        UpdatePawnStormState(GameMode, Pawn);

        auto AbilitySystemComponent = Pawn->AbilitySystemComponent;

        if (AbilitySystemComponent && !Pawn->SafeZoneAppliedGE)
        {
            if (auto Effect = ApplyOutsideSafeZoneEffect(AbilitySystemComponent))
                Pawn->SafeZoneAppliedGE = (UClass*)Effect;
        }
    }

    Pawns.Free();
}
