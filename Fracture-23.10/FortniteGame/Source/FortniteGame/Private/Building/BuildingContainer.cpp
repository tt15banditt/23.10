#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteAI/Public/Athena/AI/Systems/AthenaAIServiceLoot.h"
#include "FortniteGame/Source/FortniteGame/Public/Building/BuildingContainer.h"
#include "FortniteGame/Source/FortniteGame/Public/FortKismetLibrary.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortPickup.h"

INIT_MODULE(ABuildingContainer);

bool SpawnLoot(ABuildingContainer* Container)
{
    if (!Container || Container->bAlreadySearched)
        return false;

    auto World = UWorld::GetWorld();
    auto GameMode = World ? (AFortGameModeAthena*)World->AuthorityGameMode : nullptr;

    if (!GameMode || !GameMode->GameState)
        return false;

    auto RealTierGroup = Container->SearchLootTierGroup;

    for (auto& Pair : GameMode->RedirectAthenaLootTierGroups)
    {
        if (Pair.Key().ComparisonIndex == Container->SearchLootTierGroup.ComparisonIndex)
        {
            RealTierGroup.ComparisonIndex = Pair.Value().ComparisonIndex;
            break;
        }
    }

    TArray<FFortItemEntry*> LootDrops{};

    ChooseLootForContainer(LootDrops, RealTierGroup, -1, ((AFortGameStateAthena*)GameMode->GameState)->WorldLevel);

    for (auto& LootDrop : LootDrops)
    {
        SpawnPickup(Container, *LootDrop);
        free(LootDrop);
    }

    LootDrops.Free();

    Container->bAlreadySearched = true;
    Container->OnRep_bAlreadySearched();
    Container->SearchBounceData.SearchAnimationCount++;
    Container->BounceContainer();

    return true;
}

static void (*BeginPlayOG)(ABuildingContainer*);
static void BeginPlay(ABuildingContainer* Container)
{
    BeginPlayOG(Container);
    RegisterChestLoot(Container);
}

static void (*OnAuthorityRandomUpgradeAppliedOG)(ABuildingContainer*, FName&);
static void OnAuthorityRandomUpgradeApplied(ABuildingContainer* Container, FName& UpgradeTierGroup)
{
    // 23.10: AlternateMeshes is a plain ABuildingSMActor member, no sparse class data
    auto ChosenRandomUpgrade = Container->ChosenRandomUpgrade;
    auto ClassDefault = (ABuildingContainer*)Container->Class->ClassDefaultObject;
    auto& AlternateMeshes = ClassDefault ? ClassDefault->AlternateMeshes : Container->AlternateMeshes;

    if (ChosenRandomUpgrade < 0 || ChosenRandomUpgrade >= AlternateMeshes.Num())
        return OnAuthorityRandomUpgradeAppliedOG(Container, UpgradeTierGroup);

    Container->ReplicatedLootTier = AlternateMeshes[ChosenRandomUpgrade].Tier;
    Container->OnRep_LootTier();

    return OnAuthorityRandomUpgradeAppliedOG(Container, UpgradeTierGroup);
}

void ABuildingContainer__Init()
{
    Hook(ImageBase + Native::World::ContainerSpawnLoot, SpawnLoot);
    Hook(ImageBase + Native::World::OnAuthorityRandomUpgradeApplied, OnAuthorityRandomUpgradeApplied, OnAuthorityRandomUpgradeAppliedOG);
    Hook<ABuildingContainer>(VFT::World::BuildingContainer_BeginPlay, BeginPlay, BeginPlayOG);
}
