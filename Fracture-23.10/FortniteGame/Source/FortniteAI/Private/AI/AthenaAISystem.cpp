#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/AthenaAISystem.h"

INIT_POSTLOAD(UAthenaAISystem);
INIT_TICKER(UAthenaAISystem);

static std::vector<FWeakObjectPtr> PendingAIDestroys;

void CreateSubsystems(UAthenaAISystem* AISystem, UObject* GameMode)
{
    if (!AISystem->PerceptionManager)
        AISystem->PerceptionManager = (UAthenaAIPerceptionManager*)UGameplayStatics::SpawnObject(UAthenaAIPerceptionManager::StaticClass(), AISystem);

    if (!AISystem->AIDropper)
        AISystem->AIDropper = (UAthenaAIDropper*)UGameplayStatics::SpawnObject(UAthenaAIDropper::StaticClass(), AISystem);

    if (!AISystem->AIVehicleAvoidanceManager)
        AISystem->AIVehicleAvoidanceManager = (UAthenaAIVehicleAvoidanceManager*)UGameplayStatics::SpawnObject(UAthenaAIVehicleAvoidanceManager::StaticClass(), AISystem);

    if (AISystem->AIPopulationTracker)
        return;

    auto PopulationTracker = (UAthenaAIPopulationTracker*)UGameplayStatics::SpawnObject(UAthenaAIPopulationTracker::StaticClass(), AISystem);

    if (!PopulationTracker)
        return;

    PopulationTracker->CachedGameMode = (AFortGameModeAthena*)GameMode;

    if (AISystem->AISpawner)
        AISystem->AISpawner->OnPawnSpawnedEvent.Bind(PopulationTracker, FName(L"OnAISpawned"));

    AISystem->AIPopulationTracker = PopulationTracker;
}

static bool ClassNameContains(const UObject* Object, const char* Needle)
{
    for (auto Struct = (const UStruct*)Object->Class; Struct; Struct = Struct->SuperStruct)
        if (Struct->Name.ToString().find(Needle) != std::string::npos)
            return true;

    return false;
}

static bool HasTagContaining(const UObject* Object, const char* Needle)
{
    FGameplayTagContainer Tags{};
    GetOwnedGameplayTags(Object, Tags);

    bool bFound = false;

    for (int32 i = 0; i < Tags.GameplayTags.Num() && !bFound; i++)
        bFound = Tags.GameplayTags.Data[i].TagName.ToString().find(Needle) != std::string::npos;

    FreeGameplayTags(Tags);

    return bFound;
}

// 23.10: wildlife and bosses come from the AI spawner like player bots, so bEnableWildlife and bEnableBosses filter them here
static bool IsFilteredAI(APawn* Pawn)
{
    auto Controller = Pawn->Controller;

    if (Controller && Controller->IsA(AFortAthenaAIBotController::StaticClass()) && ((AFortAthenaAIBotController*)Controller)->bIsAnAthenaGameParticipant)
        return false;

    if (!bEnableWildlife && (ClassNameContains(Pawn, "Wildlife") || ClassNameContains(Pawn, "NPC_Pawn_Irwin") || HasTagContaining(Pawn, "Wildlife")))
        return true;

    return !bEnableBosses && (ClassNameContains(Pawn, "Boss") || HasTagContaining(Pawn, "Boss") || (Controller && ClassNameContains(Controller, "Boss")));
}

static void (*OnAISpawnedOG)(UObject*, FFrame&, void*);
static void OnAISpawned(UObject* Context, FFrame& Stack)
{
    APawn* Pawn;
    int32 RequestId;

    Stack.StepCompiledIn(&Pawn);
    Stack.StepCompiledIn(&RequestId);
    Stack.IncrementCode();

    auto PopulationTracker = (UAthenaAIPopulationTracker*)Context;

    callOG(PopulationTracker, Stack.CurrentNativeFunction, OnAISpawned, Pawn, RequestId);

    if (Pawn && IsFilteredAI(Pawn))
        PendingAIDestroys.push_back(FWeakObjectPtr(Pawn));
}

void UAthenaAISystem__PostLoad()
{
    if (!bEnableBosses || !bEnableWildlife)
        ExecHook(UAthenaAIPopulationTracker::StaticClass()->GetFunction(FName(L"OnAISpawned")), OnAISpawned, OnAISpawnedOG);
}

void UAthenaAISystem__Tick()
{
    if (PendingAIDestroys.empty())
        return;

    for (auto& WeakPawn : PendingAIDestroys)
    {
        auto Pawn = (APawn*)WeakPawn.Get();

        if (!Pawn)
            continue;

        auto Controller = Pawn->Controller;

        Pawn->K2_DestroyActor();

        if (Controller)
            Controller->K2_DestroyActor();
    }

    PendingAIDestroys.clear();
}
