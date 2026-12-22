#include "pch.h"
#include "Shared.h"

INIT_MODULE(AFortTeamMemberPedestal);

void AFortTeamMemberPedestal__Init()
{
    if constexpr (VFT::Plugins::Actor_BeginPlay != 0)
        Hook<AFortTeamMemberPedestal>(VFT::Plugins::Actor_BeginPlay, AActor::GetDefaultObj()->VTable[VFT::Plugins::Actor_BeginPlay]);
    else
        Hook<AFortTeamMemberPedestal>(VFT::Plugins::Actor_BeginPlay, nullptr); // logs the skip
}
