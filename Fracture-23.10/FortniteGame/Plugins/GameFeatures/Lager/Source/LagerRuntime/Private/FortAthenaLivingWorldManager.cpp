#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "FortniteGame/Plugins/GameFeatures/Lager/Source/LagerRuntime/Public/FortAthenaLivingWorldManager.h"

/*
* 23.10: the 32.11 event generator (GenerateEvents / TrySpawnEvent) was a reimplementation built on UE 5.6-only runtime
* layouts (SpawnerDataLimiter, pending-request / category / event sets). 23.10's Lager uses its own native generation,
* so this file only prepares the manager and gates it on bEnableWildlife.
*/

INIT_MODULE(UFortAthenaLivingWorldManager);

static void (*OnRegisterOG)(UFortAthenaLivingWorldManager*);
static void (*TickComponentOG)(UFortAthenaLivingWorldManager*, float, uint8, void*);
static void (*OnCurrentPlaylistLoadedOG)(UObject*, FFrame&, void*);

static void OnRegister(UFortAthenaLivingWorldManager* LivingWorldManager)
{
    LivingWorldManager->PrimaryComponentTick.bCanEverTick = bEnableWildlife;

    OnRegisterOG(LivingWorldManager);

    auto GameState = (AFortGameStateAthena*)LivingWorldManager->GetOwner();

    if (!GameState || !GameState->IsA(AFortGameStateAthena::StaticClass()) || GameState->Role != ENetRole::ROLE_Authority)
        return;

    for (auto Outer = LivingWorldManager->Outer; Outer; Outer = Outer->Outer)
    {
        if (Outer->IsA(UWorld::StaticClass()))
        {
            LivingWorldManager->CachedWorld = (UWorld*)Outer;
            break;
        }
    }

    if (auto AISpawner = UFortAIFunctionLibrary::GetAISpawner(LivingWorldManager))
        AISpawner->OnPawnSpawnedEvent.Bind(LivingWorldManager, FName(L"OnActorSpawned"));

    NotifyWhenPlaylistLoaded(GameState, LivingWorldManager);
}

static void TickComponent(UFortAthenaLivingWorldManager* LivingWorldManager, float DeltaTime, uint8 TickType, void* ThisTickFunction)
{
    if (bEnableWildlife)
        TickComponentOG(LivingWorldManager, DeltaTime, TickType, ThisTickFunction);
}

/* The manager loads its config (and so starts spawning) from OnCurrentPlaylistLoaded; with wildlife off it never does. */
static void OnCurrentPlaylistLoaded(UObject* Context, FFrame& Stack, void* Ret)
{
    if (bEnableWildlife)
        return OnCurrentPlaylistLoadedOG(Context, Stack, Ret);

    FName PlaylistName{};
    FGameplayTagContainer PlaylistContextTagsTemp{};

    Stack.StepCompiledIn(&PlaylistName);
    Stack.StepCompiledInRef(&PlaylistContextTagsTemp);
    Stack.IncrementCode();

    printf("[Fracture] LivingWorldManager disabled (Config bEnableWildlife = false)\n");
}

void UFortAthenaLivingWorldManager__Init()
{
    Hook<UFortAthenaLivingWorldManager>(VFT::Plugins::LivingWorldManager_OnRegister, OnRegister, OnRegisterOG);
    Hook<UFortAthenaLivingWorldManager>(VFT::Plugins::LivingWorldManager_TickComponent, TickComponent, TickComponentOG);
    ExecHook(UFortAthenaLivingWorldManager::StaticClass()->GetFunction(FName(L"OnCurrentPlaylistLoaded")), OnCurrentPlaylistLoaded, OnCurrentPlaylistLoadedOG);
}
