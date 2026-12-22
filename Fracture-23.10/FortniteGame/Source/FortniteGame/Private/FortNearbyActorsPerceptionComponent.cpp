#include "pch.h"
#include "Shared.h"

INIT_MODULE(UFortNearbyActorsPerceptionComponent);

static void (*TickComponentOG)(UFortNearbyActorsPerceptionComponent*, float, uint8, void*);
static void TickComponent(UFortNearbyActorsPerceptionComponent* Component, float DeltaTime, uint8 TickType, void* ThisTickFunction)
{
    if constexpr (Member::GameMode::NearbyPerception_CachedAIDirector != 0)
    {
        auto& CachedAIDirector = *(FWeakObjectPtr*)(uint64(Component) + Member::GameMode::NearbyPerception_CachedAIDirector);

        if (!CachedAIDirector.Get())
        {
            auto GameMode = (AFortGameModeAthena*)UWorld::GetWorld()->AuthorityGameMode;

            if (GameMode && GameMode->AIDirector)
                CachedAIDirector = FWeakObjectPtr(GameMode->AIDirector);
        }
    }

    TickComponentOG(Component, DeltaTime, TickType, ThisTickFunction);
}

void UFortNearbyActorsPerceptionComponent__Init()
{
    if constexpr (VFT::GameMode::NearbyActorsPerception_TickComponent != 0 && Member::GameMode::NearbyPerception_CachedAIDirector != 0)
    {
        constexpr auto Index = VFT::GameMode::NearbyActorsPerception_TickComponent;

        auto TickFunction = static_cast<UObject*>(UFortNearbyActorsPerceptionComponent::GetDefaultObj())->VTable[Index];

        TickComponentOG = decltype(TickComponentOG)(TickFunction);

        for (int32 i = 0; i < UObject::GObjects->Num(); i++)
        {
            auto Object = UObject::GObjects->GetByIndex(i);

            if (Object && Object->IsDefaultObject() && Object->IsA(UFortNearbyActorsPerceptionComponent::StaticClass()) && Object->VTable[Index] == TickFunction)
                VirtualSwap(Object->VTable, Index, TickComponent);
        }
    }
}
