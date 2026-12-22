#pragma once

// 23.10: there is no UFortGameStateComponent_BattleRoyaleGamePhaseLogic yet; the phase state (GamePhase, GamePhaseStep,
// WarmupCountdownEndTime, SafeZonesStartTime, SafeZoneIndicator, Aircrafts, ...) lives on AFortGameStateAthena.
#include "pch.h"

extern TArray<FVector> SafeZoneLocations;

void SetGamePhase(AFortGameStateAthena* GameState, EAthenaGamePhase GamePhase);
void SetGamePhaseStep(AFortGameStateAthena* GameState, EAthenaGamePhaseStep GamePhaseStep);
void StartAircraftPhase(AFortGameStateAthena* GameState);
void InitializeSafeZoneLocations(AFortGameStateAthena* GameState);

// Sets bIsInsideSafeZone / bIsInAnyStorm (and their OnReps, which keep the Gameplay.InsideSafeZone tag that holds GE_OutsideSafeZoneDamage
// off in step). Before the storm has formed every pawn counts as inside it.
void UpdatePawnSafeZoneState(AFortPlayerPawn* Pawn);

