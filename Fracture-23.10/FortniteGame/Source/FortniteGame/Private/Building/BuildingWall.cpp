#include "pch.h"
#include "Shared.h"

INIT_POSTLOAD(ABuildingWall);

static int64 OpenableInterfaceOffset = 0;

static void Close_Implementation(void* OpenableInterface, AController* ControllerInstigator)
{
    static auto SetIsDoorOpen = NativeFn<void (*)(ABuildingWall*, EDoorOpenStyle, TWeakObjectPtr<APawn>)>(Native::World::SetIsDoorOpen);

    auto BuildingWall = (ABuildingWall*)(__int64(OpenableInterface) - OpenableInterfaceOffset);

    if (SetIsDoorOpen)
        SetIsDoorOpen(BuildingWall, EDoorOpenStyle::Close, TWeakObjectPtr<APawn>(ControllerInstigator ? ControllerInstigator->Pawn : nullptr));
}

static void Open_Implementation(void* OpenableInterface, AController* ControllerInstigator, bool bRequestFastOpen)
{
    static auto SetIsDoorOpen = NativeFn<void (*)(ABuildingWall*, EDoorOpenStyle, TWeakObjectPtr<APawn>)>(Native::World::SetIsDoorOpen);

    auto BuildingWall = (ABuildingWall*)(__int64(OpenableInterface) - OpenableInterfaceOffset);

    BuildingWall->bFastOpenRequested = bRequestFastOpen;

    if (SetIsDoorOpen)
        SetIsDoorOpen(BuildingWall, EDoorOpenStyle::Open, TWeakObjectPtr<APawn>(ControllerInstigator ? ControllerInstigator->Pawn : nullptr));
}

void ABuildingWall__PostLoad()
{
    if constexpr (VFT::World::Openable_Close == 0 || VFT::World::Openable_Open == 0 || Native::World::SetIsDoorOpen == 0)
    {
        printf("[Fracture] BuildingWall door hooks skipped (23.10 offsets not set in Offsets/World.h)\n");
        return;
    }

    auto OpenableInterface = ABuildingWall::GetDefaultObj()->GetInterface(IOpenableInterface::StaticClass());

    if (!OpenableInterface)
        return;

    OpenableInterfaceOffset = __int64(OpenableInterface) - __int64(ABuildingWall::GetDefaultObj());

    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Object = UObject::GObjects->GetByIndex(i);

        if (Object && Object->IsDefaultObject() && Object->IsA(ABuildingWall::StaticClass()))
        {
            auto OpenableVft = *(void***)(__int64(Object) + OpenableInterfaceOffset);

            VirtualSwap(OpenableVft, VFT::World::Openable_Close, Close_Implementation);
            VirtualSwap(OpenableVft, VFT::World::Openable_Open, Open_Implementation);
        }
    }
}
