#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteAI/Public/Athena/AI/Systems/AthenaAIServiceLoot.h"

static UAthenaAIServiceLoot* GetStartedServiceLoot()
{
    auto World = UWorld::GetWorld();
    auto Service = World ? UAthenaAIBlueprintLibrary::GetAIServiceLoot(World) : nullptr;

    return Service && (*(uint8*)(uint64(Service) + Member::FortniteAI::AIService_Flags) & 1) ? Service : nullptr;
}

void RegisterPickupLoot(AFortPickup* Pickup)
{
    static auto RegisterPickupLootInOctree = NativeFn<void (*)(UAthenaAIServiceLoot*, AFortPickup*)>(Native::FortniteAI::ServiceLoot_RegisterPickupLootInOctree);

    if (auto Service = RegisterPickupLootInOctree ? GetStartedServiceLoot() : nullptr)
        RegisterPickupLootInOctree(Service, Pickup);
}

void RegisterChestLoot(ABuildingContainer* Container)
{
    static auto RegisterChestLootInOctree = NativeFn<void (*)(UAthenaAIServiceLoot*, ABuildingContainer*, uint8)>(Native::FortniteAI::ServiceLoot_RegisterChestLootInOctree);

    if (auto Service = RegisterChestLootInOctree ? GetStartedServiceLoot() : nullptr)
        RegisterChestLootInOctree(Service, Container, Container->bAlreadySearched);
}
