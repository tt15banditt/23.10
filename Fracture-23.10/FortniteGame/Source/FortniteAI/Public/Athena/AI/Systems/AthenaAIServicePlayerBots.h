#pragma once
#include "pch.h"

void ForceAllExitAircraft(UAthenaAIServicePlayerBots* Service);
void FinishPendingRespawns(UAthenaAIServicePlayerBots* Service);
void UnspawnBotFromWarmup(UAthenaAIServicePlayerBots* Service);
void PlacePlayerBotsInAircraft(UAthenaAIServicePlayerBots* Service, AFortGameStateAthena* GameState);
void BoardPlayerBots(UAthenaAIServicePlayerBots* Service, AFortGameStateAthena* GameState);
void AssignPlayerBotName(AFortAthenaAIBotController* Controller);

