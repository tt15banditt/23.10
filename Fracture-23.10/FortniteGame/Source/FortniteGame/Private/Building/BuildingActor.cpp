#include "pch.h"
#include "Shared.h"

INIT_MODULE(ABuildingActor);

static void (*BroadcastNotifyBuildingNetCullDistChangeOG)(void*, ABuildingActor*, float);
static void BroadcastNotifyBuildingNetCullDistChange(void* Delegate, ABuildingActor* BuildingActor, float CullDistance)
{
    BroadcastNotifyBuildingNetCullDistChangeOG(Delegate, BuildingActor, CullDistance);

    static auto SetCullDistanceOverride = NativeFn<void (*)(AActor*, float)>(Native::World::SetCullDistanceOverride);

    if (!SetCullDistanceOverride || Delegate != GlobalPtr<void>(Native::World::BuildingNetCullDistChangeDelegate) || !BuildingActor)
        return;

    auto NetCullDistance = CullDistance + 1000.f;
    SetCullDistanceOverride(BuildingActor, NetCullDistance * NetCullDistance);
}

void ABuildingActor__Init()
{
    Hook(ImageBase + Native::World::BroadcastNotifyBuildingNetCullDistChange, BroadcastNotifyBuildingNetCullDistChange, BroadcastNotifyBuildingNetCullDistChangeOG);
}
