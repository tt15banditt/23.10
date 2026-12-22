#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_MODULE(AFortAthenaVehicle);
INIT_POSTLOAD(AFortAthenaVehicle);

// 23.10: FVehicleDamageablePart has ConfigIndex/BoneIndex/ShapeIndex instead of BoneName/ShapeName; names come from the config
static int64 VehicleInterfaceOffset = 0;

static AFortAthenaVehicle* GetVehicleFromInterface(void* VehicleInterface)
{
    return (AFortAthenaVehicle*)(__int64(VehicleInterface) - VehicleInterfaceOffset);
}

static void ApplyVehicleMod(void* VehicleInterface, const FGameplayTag* ModTag, AActor* EventInstigator)
{
    static auto GetModConfig = NativeFn<UFortVehicleModConfig* (*)(void*, const FGameplayTag*)>(Native::World::GetVehicleModConfig);
    static auto ApplyToVehicleInternal = NativeFn<void (*)(UFortVehicleModConfig*, void*)>(Native::World::VehicleModApplyToVehicleInternal);

    auto Vehicle = GetVehicleFromInterface(VehicleInterface);

    if (!ModTag || Vehicle->Role != ENetRole::ROLE_Authority || !GetModConfig || !ApplyToVehicleInternal)
        return;

    if constexpr (VFT::World::VehicleInterface_CanApplyMod != 0)
    {
        auto CanApplyMod = (bool (*)(void*, const FGameplayTag*))(*(void***)VehicleInterface)[VFT::World::VehicleInterface_CanApplyMod];

        if (!CanApplyMod(VehicleInterface, ModTag))
            return;
    }

    auto ModConfig = GetModConfig(VehicleInterface, ModTag);

    if (!ModConfig)
        return;

    static auto AppliedVehicleModTagsName = FName(L"AppliedVehicleModTags");

    UBlueprintGameplayTagLibrary::AddGameplayTag(Vehicle->AppliedVehicleModTags, *ModTag);
    UNetPushModelHelpers::MarkPropertyDirty(Vehicle, AppliedVehicleModTagsName);

    ApplyToVehicleInternal(ModConfig, VehicleInterface);
}

static void RemoveVehicleMod(void* VehicleInterface, const FGameplayTag* ModTag)
{
    static auto GetModConfig = NativeFn<UFortVehicleModConfig* (*)(void*, const FGameplayTag*)>(Native::World::GetVehicleModConfig);
    static auto RemoveFromVehicleInternal = NativeFn<void (*)(UFortVehicleModConfig*, void*)>(Native::World::VehicleModRemoveFromVehicleInternal);

    auto Vehicle = GetVehicleFromInterface(VehicleInterface);

    if (!ModTag || Vehicle->Role != ENetRole::ROLE_Authority)
        return;

    if (GetModConfig && RemoveFromVehicleInternal)
    {
        if (auto ModConfig = GetModConfig(VehicleInterface, ModTag))
            RemoveFromVehicleInternal(ModConfig, VehicleInterface);
    }

    static auto AppliedVehicleModTagsName = FName(L"AppliedVehicleModTags");

    UBlueprintGameplayTagLibrary::RemoveGameplayTag(Vehicle->AppliedVehicleModTags, *ModTag);
    UNetPushModelHelpers::MarkPropertyDirty(Vehicle, AppliedVehicleModTagsName);
}

template <typename Fn>
static void UpdateDamageableParts(AFortAthenaVehicle* Vehicle, Fn&& Update)
{
    static auto RefreshDamageablePartsInternal = NativeFn<void (*)(AFortAthenaVehicle*, const TArray<FVehicleDamageablePart>&)>(Native::World::RefreshDamageablePartsInternal);
    static auto DamageablePartsName = FName(L"DamageableParts");

    TArray<FVehicleDamageablePart> PrevDamageableParts;

    for (auto& PrevPart : Vehicle->DamageableParts)
        PrevDamageableParts.Add(PrevPart);

    Update();

    UNetPushModelHelpers::MarkPropertyDirty(Vehicle, DamageablePartsName);

    if (RefreshDamageablePartsInternal)
        RefreshDamageablePartsInternal(Vehicle, PrevDamageableParts);
    else
        Vehicle->OnRep_DamageableParts(PrevDamageableParts);

    PrevDamageableParts.Free();
}

static void (*PostInitializeComponentsOG)(AFortAthenaVehicle*);
static void PostInitializeComponents(AFortAthenaVehicle* Vehicle)
{
    PostInitializeComponentsOG(Vehicle);

    auto VehicleConfigs = Vehicle->FortPhysicsVehicleConfigs;

    if (Vehicle->Role != ENetRole::ROLE_Authority || !VehicleConfigs)
        return;

    Vehicle->ServerSetDestructionInfo(VehicleConfigs->SelfDestructTime, VehicleConfigs->MaxTimeZeroHealth, VehicleConfigs->MaxTimeSelfDestructCleanup, VehicleConfigs->MaxTimeExplosion);

    if (Vehicle->DamageableParts.Num() > 0)
        return;

    UpdateDamageableParts(Vehicle, [&]()
    {
        for (int32 i = 0; i < VehicleConfigs->DamageableParts.Num(); i++)
        {
            auto& PartConfig = VehicleConfigs->DamageableParts[i];

            FVehicleDamageablePart Part{};
            Part.ConfigIndex = i;
            Part.BoneIndex = -1;
            Part.ShapeIndex = -1;
            Part.Health = PartConfig.bStartsDisabled ? 0.f : PartConfig.MaxHealth.Evaluate();
            Part.bConsideredCriticalHit = PartConfig.bConsideredCriticalHit;

            Vehicle->DamageableParts.Add(Part);
        }
    });
}

static FVehicleDamageablePartConfig* GetPartConfig(AFortAthenaVehicle* Vehicle, FVehicleDamageablePart& Part)
{
    auto VehicleConfigs = Vehicle->FortPhysicsVehicleConfigs;

    return VehicleConfigs && VehicleConfigs->DamageableParts.IsValidIndex(Part.ConfigIndex) ? &VehicleConfigs->DamageableParts[Part.ConfigIndex] : nullptr;
}

static void RepairDamageablePart(AFortAthenaVehicle* Vehicle, const FName& ShapeName, float NewHealthPercent)
{
    if (Vehicle->Role != ENetRole::ROLE_Authority)
        return;

    for (auto& Part : Vehicle->DamageableParts)
    {
        auto PartConfig = GetPartConfig(Vehicle, Part);

        if (!PartConfig || PartConfig->ShapeName != ShapeName)
            continue;

        UpdateDamageableParts(Vehicle, [&]()
        {
            Part.Health = PartConfig->MaxHealth.Evaluate() * NewHealthPercent;
        });
        break;
    }
}

static void BreakDamageablePart(AFortAthenaVehicle* Vehicle, const FName& ShapeName)
{
    RepairDamageablePart(Vehicle, ShapeName, 0.f);
}

static void (*RepairAllDamageablePartsOG)(AFortAthenaVehicle*, float);
static void RepairAllDamageableParts(AFortAthenaVehicle* Vehicle, float NewHealthPercent)
{
    if (Vehicle->Role == ENetRole::ROLE_Authority && Vehicle->FortPhysicsVehicleConfigs)
    {
        UpdateDamageableParts(Vehicle, [&]()
        {
            for (auto& Part : Vehicle->DamageableParts)
            {
                if (auto PartConfig = GetPartConfig(Vehicle, Part))
                    Part.Health = PartConfig->MaxHealth.Evaluate() * NewHealthPercent;
            }
        });
    }

    if (Vehicle->IsA(AFortDagwoodVehicle::StaticClass()) && RepairAllDamageablePartsOG)
        RepairAllDamageablePartsOG(Vehicle, NewHealthPercent);
}

static void DestroyAllDamageableParts(UObject* Context, FFrame& Stack, void* Ret)
{
    Stack.IncrementCode();

    auto Vehicle = (AFortAthenaVehicle*)Context;

    if (Vehicle->Role != ENetRole::ROLE_Authority)
        return;

    UpdateDamageableParts(Vehicle, [&]()
    {
        for (auto& Part : Vehicle->DamageableParts)
            Part.Health = 0.f;
    });
}

static void (*AbsorbDamageIntoDamagablePartOG)(AFortAthenaVehicle*, float&, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AFortPlayerPawn*);
static void AbsorbDamageIntoDamagablePart(AFortAthenaVehicle* Vehicle, float& Damage, const FGameplayTagContainer& DamageTags, const FGameplayEffectContextHandle& EffectContext, AController* EventInstigator, AActor* DamageCauser, AFortPlayerPawn* InstigatorPawn)
{
    static auto GetVehicleBulletCollisionComponent = NativeFn<UPrimitiveComponent* (*)(AFortAthenaVehicle*)>(Native::World::GetVehicleBulletCollisionComponent);
    static auto NeverBreakVehiclePartTag = FGameplayTag{ FName(L"Gameplay.Damage.NeverBreakVehiclePart") };
    static auto AlwaysBreakVehiclePartTag = FGameplayTag{ FName(L"Gameplay.Damage.AlwaysBreakVehiclePart") };

    FFortGameplayEffectContext* Context = nullptr;

    if constexpr (Member::World::EffectContextHandle_Data != 0)
        Context = *(FFortGameplayEffectContext**)(__int64(&EffectContext) + Member::World::EffectContextHandle_Data);

    auto BulletCollisionComponent = GetVehicleBulletCollisionComponent ? GetVehicleBulletCollisionComponent(Vehicle) : nullptr;

    if constexpr (VFT::World::EffectContext_GetHitResult != 0)
    {
        if (Vehicle->Role == ENetRole::ROLE_Authority && Damage > 0.f && Context && BulletCollisionComponent && !DamageTags.HasTag(NeverBreakVehiclePartTag))
        {
            FHitResult HitResult{};
            FVector HitDirection{};

            ((void (*)(FFortGameplayEffectContext*, AActor*, AActor*, FHitResult*, FVector*))(*(void***)Context)[VFT::World::EffectContext_GetHitResult])(Context, Vehicle, EventInstigator, &HitResult, &HitDirection);

            // 23.10: the part stores the aggregate geometry index directly, so no body setup lookup is needed
            for (int32 i = 0; HitResult.Component.Get() == BulletCollisionComponent && i < Vehicle->DamageableParts.Num(); i++)
            {
                auto& Part = Vehicle->DamageableParts[i];

                if (Part.ShapeIndex != HitResult.ElementIndex || Part.Health <= 0.f)
                    continue;

                UpdateDamageableParts(Vehicle, [&]()
                {
                    auto AbsorbedDamage = (std::min)(Damage, Part.Health);

                    Damage = (std::max)(Damage - Part.Health, 0.f);
                    Part.Health = DamageTags.HasTag(AlwaysBreakVehiclePartTag) ? 0.f : Part.Health - AbsorbedDamage;

                    if (AbsorbedDamage > 0.f && InstigatorPawn && InstigatorPawn->Controller && InstigatorPawn->Controller->IsA(AFortPlayerController::StaticClass()))
                        ((AFortPlayerController*)InstigatorPawn->Controller)->ClientAddDamageNumber(AbsorbedDamage, Vehicle, InstigatorPawn, EffectContext, DamageTags, Context->bIsCriticalHit, HitResult.ImpactPoint, HitResult.ImpactNormal);
                });
                break;
            }
        }
    }

    if (Vehicle->IsA(AFortDagwoodVehicle::StaticClass()) && AbsorbDamageIntoDamagablePartOG)
        AbsorbDamageIntoDamagablePartOG(Vehicle, Damage, DamageTags, EffectContext, EventInstigator, DamageCauser, InstigatorPawn);
}

static void PatchIfReturnStub(void** Slot, void* Detour)
{
    if (*(uint8*)*Slot == 0xC3 || *(uint8*)*Slot == 0xC2)
        Patch<void*>(uint64(Slot), Detour);
}

static void PatchVehicleVtables()
{
    const std::pair<uint32, void*> DamageablePartVirtuals[] = {
        { VFT::World::Vehicle_BreakDamageablePart, (void*)BreakDamageablePart },
        { VFT::World::Vehicle_RepairDamageablePart, (void*)RepairDamageablePart },
        { VFT::World::Vehicle_RepairAllDamageableParts, (void*)RepairAllDamageableParts },
        { VFT::World::Vehicle_AbsorbDamageIntoDamagablePart, (void*)AbsorbDamageIntoDamagablePart }
    };

    if (auto DefaultVehicle = AFortAthenaVehicle::GetDefaultObj())
    {
        auto VehicleInterface = (uint8*)DefaultVehicle->GetInterface(IFortVehicleInterface::StaticClass());
        VehicleInterfaceOffset = VehicleInterface ? VehicleInterface - (uint8*)DefaultVehicle : 0;
    }

    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Object = UObject::GObjects->GetByIndex(i);

        if (!Object || !Object->IsDefaultObject() || !Object->IsA(AFortAthenaVehicle::StaticClass()))
            continue;

        for (auto& [Index, Detour] : DamageablePartVirtuals)
        {
            if (Index)
                PatchIfReturnStub(&Object->VTable[Index], Detour);
        }

        auto VehicleInterface = (uint8*)Object->GetInterface(IFortVehicleInterface::StaticClass());

        if (!VehicleInterface || !VehicleInterfaceOffset || VehicleInterface != (uint8*)Object + VehicleInterfaceOffset)
            continue;

        auto InterfaceVft = *(void***)VehicleInterface;

        if constexpr (VFT::World::VehicleInterface_RemoveVehicleMod != 0)
            PatchIfReturnStub(&InterfaceVft[VFT::World::VehicleInterface_RemoveVehicleMod], (void*)RemoveVehicleMod);

        if constexpr (VFT::World::VehicleInterface_ApplyVehicleMod != 0)
            PatchIfReturnStub(&InterfaceVft[VFT::World::VehicleInterface_ApplyVehicleMod], (void*)ApplyVehicleMod);
    }
}

void AFortAthenaVehicle__Init()
{
    ExecHook(FindFunction(AFortAthenaVehicle::StaticClass(), "DestroyAllDamageableParts"), DestroyAllDamageableParts);

    PatchVehicleVtables();

    Hook(ImageBase + Native::World::VehiclePostInitializeComponents, PostInitializeComponents, PostInitializeComponentsOG);
    Hook(ImageBase + Native::World::AbsorbDamageIntoDamagablePart, AbsorbDamageIntoDamagablePart, AbsorbDamageIntoDamagablePartOG);
    Hook(ImageBase + Native::World::RepairAllDamageableParts, RepairAllDamageableParts, RepairAllDamageablePartsOG);
}

void AFortAthenaVehicle__PostLoad()
{
    PatchVehicleVtables();
}
