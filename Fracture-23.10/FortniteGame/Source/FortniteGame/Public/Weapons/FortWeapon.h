#pragma once
#include "pch.h"

// WeaponModsCodeRuntime does not exist in 23.10: opaque type so callers keep compiling, both functions are no-ops.
class UFortWeaponModSetData;

UFortWeaponModSetData* GetRandomWeaponModSetData(const UObject* WorldContext, const UFortWeaponItemDefinition* WeaponItemDefinition);
void ApplyModSetToPickup(const UFortWeaponModSetData* ModSet, AFortPickup* WeaponPickup);
