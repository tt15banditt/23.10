#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Weapons/FortWeapon.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_POSTLOAD(AFortWeapon);

static void (*K2_OnUnEquipOG)(AFortWeapon*);
static void K2_OnUnEquip(AFortWeapon* Weapon)
{
    RemoveWeaponAbilities(Weapon);

    K2_OnUnEquipOG(Weapon);
}

// 23.10 has no weapon mods (WeaponModsCodeRuntime): no mod set is ever rolled or applied.
UFortWeaponModSetData* GetRandomWeaponModSetData(const UObject* WorldContext, const UFortWeaponItemDefinition* WeaponItemDefinition)
{
    return nullptr;
}

void ApplyModSetToPickup(const UFortWeaponModSetData* ModSet, AFortPickup* WeaponPickup)
{
}

void AFortWeapon__PostLoad()
{
    Hook(ImageBase + Native::Pawn::K2_OnUnEquip, K2_OnUnEquip, K2_OnUnEquipOG);
}
