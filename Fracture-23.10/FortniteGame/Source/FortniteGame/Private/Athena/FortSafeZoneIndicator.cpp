#include "pch.h"
#include "Shared.h"

INIT_POSTLOAD(AFortSafeZoneIndicator);

static void GetPhaseInfo(UObject* Context, FFrame& Stack, bool* Ret)
{
    FFortSafeZonePhaseInfo OutSafeZonePhaseTemp{};
    auto& OutSafeZonePhase = Stack.StepCompiledInRef(&OutSafeZonePhaseTemp);
    int32 InPhaseToGet;
    Stack.StepCompiledIn(&InPhaseToGet);
    Stack.IncrementCode();

    // 23.10: no SafeZonePhases field in the SDK, the phases come from GetSafeZonePhases
    auto SafeZoneIndicator = (AFortSafeZoneIndicator*)Context;
    auto SafeZonePhases = SafeZoneIndicator->GetSafeZonePhases();

    *Ret = SafeZonePhases.IsValidIndex(InPhaseToGet);

    if (*Ret)
        memcpy((PBYTE)&OutSafeZonePhase, (PBYTE)&SafeZonePhases[InPhaseToGet], sizeof(FFortSafeZonePhaseInfo));

    SafeZonePhases.Free();
}

void AFortSafeZoneIndicator__PostLoad()
{
    ExecHook(FindFunction(AFortSafeZoneIndicator::StaticClass(), "GetPhaseInfo"), GetPhaseInfo);
}
