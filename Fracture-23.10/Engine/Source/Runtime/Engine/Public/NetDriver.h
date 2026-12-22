#pragma once
#include "pch.h"

/*
* True when the native listen offsets (Native::Engine::GetWorldContextFromWorld, CreateNetDriver_Local, SetWorld, InitListen)
* are not set for 23.10. LaunchWindows then opens the map with "?listen" and the engine creates the GameNetDriver itself,
* so FortGameModeAthena must skip its manual CreateNetDriver_Local / InitListen path.
*/
bool Fracture_UsesEngineListen();
