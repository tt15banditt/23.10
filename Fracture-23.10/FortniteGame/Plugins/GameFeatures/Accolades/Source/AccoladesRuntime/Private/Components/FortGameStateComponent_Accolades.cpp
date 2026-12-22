#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Plugins/GameFeatures/Accolades/Source/AccoladesRuntime/Public/Components/FortGameStateComponent_Accolades.h"

// 23.10 has no AccoladesRuntime: the public functions stay as no-ops so the quest and ability code still links.

void ProcessAccoladeEvent(AFortPlayerControllerAthena* PlayerController, FGameplayTagContainer* ContextTags, const std::function<int32(const FInstancedStruct&, FName)>& EvaluateFilter)
{
}

bool HasAccoladeGameplayEvent(FGameplayTag EventTag)
{
    return false;
}
