#include "pch.h"
#include "Shared.h"

INIT_POSTLOAD(AFortWeaponRanged);

/*
* 32.11 exec-hooked AFortWeaponRanged::ServerNotifyPawnHit (hitscan projectile hits) and ServerSetScopedThirdPersonTargeting.
* Neither RPC exists on AFortWeaponRanged in 23.10 (projectile hits go through AFortProjectileAthena natively,
* and there is no scoped third person optic), so nothing is hooked here.
*/
void AFortWeaponRanged__PostLoad()
{
}
