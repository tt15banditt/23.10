#include "pch.h"
#include "Shared.h"

INIT_POSTLOAD(AFortPlayerControllerGameplay);

void AFortPlayerControllerGameplay__PostLoad()
{
    // 23.10 has no vehicle mods (UFortVehicleModComponent / ServerVehicleModSeatRpc), nothing to hook here
}
