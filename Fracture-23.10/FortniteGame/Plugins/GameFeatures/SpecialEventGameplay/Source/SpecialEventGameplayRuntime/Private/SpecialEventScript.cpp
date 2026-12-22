#include "pch.h"
#include "Shared.h"

INIT_MODULE(ASpecialEventScript);

// 23.10: FPhaseInfo has no DataLayers and there is no UDataLayerManager, so phases do not toggle data layers here
static void (*ActivatePhaseOG)(ASpecialEventScript*, int32, float);
static void ActivatePhase(ASpecialEventScript* SpecialEventScript, int32 IndexToActivate, float SequenceTimeOffset)
{
    SpecialEventScript->ReplicatedActivePhaseIndex = IndexToActivate;

    ActivatePhaseOG(SpecialEventScript, IndexToActivate, SequenceTimeOffset);
}

void ASpecialEventScript__Init()
{
    Hook(ImageBase + Native::GameMode::SpecialEventScript_ActivatePhase, ActivatePhase, ActivatePhaseOG);
}
