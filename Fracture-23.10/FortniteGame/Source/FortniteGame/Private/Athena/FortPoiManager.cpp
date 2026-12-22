#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/ControllerComponents/FortControllerComponent_MapDiscoverability.h"

INIT_MODULE(AFortPoiManager);

// 23.10 SDK has no FFastArraySerializer helpers (UE 5.1 MarkItemDirty)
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

    if (++Array.ArrayReplicationKey == -1)
        Array.ArrayReplicationKey++;

    *(int32*)(__int64(&Array) + Member::GameMode::FastArraySerializer_CachedNumItems) = -1;
    *(int32*)(__int64(&Array) + Member::GameMode::FastArraySerializer_CachedNumItems + 4) = -1;
}

static void (*ProcessTagDeltaForControllerOG)(AFortPoiManager*, AFortPlayerControllerGameplay*, TArray<FGameplayTag>&, TArray<FGameplayTag>&);
static void ProcessTagDeltaForController(AFortPoiManager* PoiManager, AFortPlayerControllerGameplay* PlayerController, TArray<FGameplayTag>& ExitedTags, TArray<FGameplayTag>& EnteredTags)
{
    static auto CanVisitPoi = NativeFn<bool (*)(AFortPlayerControllerGameplay*)>(Native::GameMode::CanVisitPoi);

    auto PlayerControllerAthena = PlayerController && PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()) ? (AFortPlayerControllerAthena*)PlayerController : nullptr;
    auto Component = PlayerControllerAthena ? PlayerControllerAthena->DiscoverabilityComponent : nullptr;

    if (Component)
        AddDiscoveredData(PoiManager, PlayerControllerAthena, Component);

    ProcessTagDeltaForControllerOG(PoiManager, PlayerController, ExitedTags, EnteredTags);

    if (!Component || (CanVisitPoi && !CanVisitPoi(PlayerController)))
        return;

    if constexpr (Member::GameMode::MapDiscoverability_bDisabled != 0)
    {
        if (*(bool*)(__int64(Component) + Member::GameMode::MapDiscoverability_bDisabled))
            return;
    }

    for (auto& Tag : EnteredTags)
    {
        auto Entry = FindEntry(Component, Tag);

        if (!Entry || Entry->VisitCounter != 0)
            continue;

        Entry->bDiscovered = true;
        Entry->VisitCounter++;
        MarkItemDirty(Component->DiscoveredData, *Entry);
    }
}

void AFortPoiManager__Init()
{
    Hook(ImageBase + Native::GameMode::ProcessTagDeltaForController, ProcessTagDeltaForController, ProcessTagDeltaForControllerOG);
}
