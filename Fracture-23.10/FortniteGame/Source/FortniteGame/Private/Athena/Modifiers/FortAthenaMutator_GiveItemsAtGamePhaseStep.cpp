#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_POSTLOAD(AFortAthenaMutator_GiveItemsAtGamePhaseStep);

static void OnGamePhaseStepChanged(UObject* Context, FFrame& Stack)
{
    // 23.10: (SafeZoneInterface, GamePhaseStep) instead of FFortGamePhaseStepUpdatedEvent
    TScriptInterface<IFortSafeZoneInterface> SafeZoneInterface;
    EAthenaGamePhaseStep GamePhaseStep;
    Stack.StepCompiledIn(&SafeZoneInterface);
    Stack.StepCompiledIn(&GamePhaseStep);
    Stack.IncrementCode();

    auto Mutator = (AFortAthenaMutator_GiveItemsAtGamePhaseStep*)Context;

    if (GamePhaseStep != Mutator->PhaseToGiveItems || !Mutator->CachedGameMode)
        return;

    for (auto& PlayerController : Mutator->CachedGameMode->AlivePlayers)
    {
        for (auto& Item : Mutator->ItemsToGive)
            GiveItem(PlayerController->WorldInventory, Item.ItemToDrop, (int)Item.NumberToGive.Evaluate());
    }
}

void AFortAthenaMutator_GiveItemsAtGamePhaseStep__PostLoad()
{
    ExecHook(FindFunction(AFortAthenaMutator_GiveItemsAtGamePhaseStep::StaticClass(), "OnGamePhaseStepChanged"), OnGamePhaseStepChanged);
}
