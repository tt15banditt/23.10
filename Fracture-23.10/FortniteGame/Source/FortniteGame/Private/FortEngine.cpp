#include "pch.h"
#include "Shared.h"

INIT_MODULE(UFortEngine);

static float GetMaxTickRate(UEngine* Engine, float DeltaTime, bool bAllowFrameRateSmoothing)
{
    return 30.f;
}

static uint32_t CheckCheckpointHeartBeat()
{
    return -1;
}

void UFortEngine__Init()
{
    Hook(ImageBase + Native::Engine::GetMaxTickRate, GetMaxTickRate);

    if constexpr (Native::Engine::GetMaxTickRate == 0)
        UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), L"t.MaxFPS 30", nullptr);
    Hook(ImageBase + Native::Engine::CheckCheckpointHeartBeat, CheckCheckpointHeartBeat);

    WriteGlobal<float>(Native::Engine::FortEngineFloatGlobal, 0.0f);
}
