#include "pch.h"
#include "Shared.h"

INIT_MODULE(AGameStateBase);

// 23.10 returns float here (32.11: double).
static float GetServerWorldTimeSeconds(AGameStateBase* GameState)
{
    return (float)UGameplayStatics::GetTimeSeconds(GameState);
}

void AGameStateBase__Init()
{
    Hook(ImageBase + Native::Engine::GetServerWorldTimeSeconds, GetServerWorldTimeSeconds);
}
