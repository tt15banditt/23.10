#include "pch.h"
#include "Shared.h"

INIT_MODULE(AFortOctopusTowhookAttachableProjectile);

static void (*OnRep_ReplicatedAttachedInfoOG)(AFortOctopusTowhookAttachableProjectile*);
static void OnRep_ReplicatedAttachedInfo(AFortOctopusTowhookAttachableProjectile* Projectile)
{
    OnRep_ReplicatedAttachedInfoOG(Projectile);

    auto OwningVehicle = Projectile->OwningVehicle;

    if (!OwningVehicle)
        return;

    auto Component = (UPrimitiveComponent*)Projectile->AttachedInfo.Hit.Component.Get();

    if (!Component)
        return;

    static auto CanGrappleToComponent = NativeFn<bool (*)(AFortOctopusVehicle*, UActorComponent*)>(Native::Pawn::CanGrappleToComponent);

    if (CanGrappleToComponent && !CanGrappleToComponent(OwningVehicle, Component))
        return;

    OwningVehicle->ReplicatedAttachState.Component = Component;
    (FVector&)OwningVehicle->ReplicatedAttachState.LocalLocation = UKismetMathLibrary::InverseTransformLocation(Component->K2_GetComponentToWorld(), Projectile->AttachedInfo.Hit.Location);
    (FVector&)OwningVehicle->ReplicatedAttachState.LocalNormal = UKismetMathLibrary::InverseTransformDirection(Component->K2_GetComponentToWorld(), Projectile->AttachedInfo.Hit.Normal);
    OwningVehicle->OnRep_ReplicatedAttachState();
}

void AFortOctopusTowhookAttachableProjectile__Init()
{
    // VTable is ambiguous on classes with interfaces in the 23.10 SDK, so swap on the UObject vtable directly
    auto VTable = static_cast<UObject*>(AFortOctopusTowhookAttachableProjectile::GetDefaultObj())->VTable;

    if constexpr (VFT::Pawn::OnRep_ReplicatedAttachedInfo != 0)
        OnRep_ReplicatedAttachedInfoOG = decltype(OnRep_ReplicatedAttachedInfoOG)(VTable[VFT::Pawn::OnRep_ReplicatedAttachedInfo]);

    VirtualSwap(VTable, VFT::Pawn::OnRep_ReplicatedAttachedInfo, OnRep_ReplicatedAttachedInfo);
}
