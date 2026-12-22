#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortAthenaSupplyDrop.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortPickup.h"

INIT_MODULE(AFortAthenaSupplyDrop);
INIT_POSTLOAD(AFortAthenaSupplyDrop);

void SpawnPickup(UObject* Context, FFrame& Stack, AFortPickup** Ret)
{
    UFortWorldItemDefinition* ItemDefinition;
    int32 NumberToSpawn;
    AFortPawn* TriggeringPawn;
    FVector Position;
    FVector Direction;
    Stack.StepCompiledIn(&ItemDefinition);
    Stack.StepCompiledIn(&NumberToSpawn);
    Stack.StepCompiledIn(&TriggeringPawn);
    Stack.StepCompiledIn(&Position);
    Stack.StepCompiledIn(&Direction);
    Stack.IncrementCode();

    auto Stats = ItemDefinition->IsA(UFortWeaponItemDefinition::StaticClass()) ? GetStats((UFortWeaponItemDefinition*)ItemDefinition) : nullptr;

    *Ret = SpawnPickup(Position, ItemDefinition, NumberToSpawn, Stats ? Stats->ClipSize : 0, EFortPickupSourceTypeFlag::Other, EFortPickupSpawnSource::SupplyDrop);
}

// 23.10: the spawn data lives on AFortGameModeAthena and the phase on AFortGameStateAthena (no GamePhaseLogic component)
static FFortSupplyDropGamePhaseData* GetSupplyDropGamePhaseData(AFortAthenaSupplyDrop* SupplyDrop)
{
    auto World = UWorld::GetWorld();
    auto GameMode = World && World->AuthorityGameMode && World->AuthorityGameMode->IsA(AFortGameModeAthena::StaticClass()) ? (AFortGameModeAthena*)World->AuthorityGameMode : nullptr;
    auto GameState = GameMode ? (AFortGameStateAthena*)GameMode->GameState : nullptr;

    if (!GameState)
        return nullptr;

    for (auto& SpawnData : GameMode->SupplyDropSpawnDataList)
    {
        if (!SpawnData.SupplyDropInfo || SpawnData.SupplyDropInfo->SupplyDropClass.Get() != SupplyDrop->Class)
            continue;

        for (auto& GamePhaseData : SpawnData.SupplyDropInfo->GamePhaseData)
        {
            if (GamePhaseData.GamePhase == GameState->GamePhase)
                return &GamePhaseData;
        }
    }

    return nullptr;
}

static void GetSupplyDropSpeedData(UObject* Context, FFrame& Stack, void* Ret)
{
    float MinSpeedTemp = 0.f;
    auto& MinSpeed = Stack.StepCompiledInRef(&MinSpeedTemp);
    float MaxSpeedTemp = 0.f;
    auto& MaxSpeed = Stack.StepCompiledInRef(&MaxSpeedTemp);
    Stack.IncrementCode();

    auto GamePhaseData = GetSupplyDropGamePhaseData((AFortAthenaSupplyDrop*)Context);

    MinSpeed = GamePhaseData ? (float)(int32)GamePhaseData->SupplyDropMinSpeed.Evaluate() : 280.f;
    MaxSpeed = GamePhaseData ? (float)(int32)GamePhaseData->SupplyDropMaxSpeed.Evaluate() : 500.f;
}

static void (*GetSupplyDropSpawnDataOG)(AFortAthenaSupplyDrop*, float&, float&);
static void GetSupplyDropSpawnData(AFortAthenaSupplyDrop* SupplyDrop, float& MinSpawnHeight, float& MaxSpawnHeight)
{
    auto GamePhaseData = GetSupplyDropGamePhaseData(SupplyDrop);

    if (!GamePhaseData)
        return GetSupplyDropSpawnDataOG(SupplyDrop, MinSpawnHeight, MaxSpawnHeight);

    MinSpawnHeight = (float)(int32)GamePhaseData->SupplyDropMinSpawnHeight.Evaluate();
    MaxSpawnHeight = (float)(int32)GamePhaseData->SupplyDropMaxSpawnHeight.Evaluate();
}

void AFortAthenaSupplyDrop__Init()
{
    Hook(ImageBase + Native::GameMode::GetSupplyDropSpawnData, GetSupplyDropSpawnData, GetSupplyDropSpawnDataOG);
}

void AFortAthenaSupplyDrop__PostLoad()
{
    ExecHook(FindFunction(AFortAthenaSupplyDrop::StaticClass(), "SpawnPickup"), (void (*)(UObject*, FFrame&, AFortPickup**))SpawnPickup);
    ExecHook(FindFunction(AFortAthenaSupplyDrop::StaticClass(), "GetSupplyDropSpeedData"), GetSupplyDropSpeedData);
}
