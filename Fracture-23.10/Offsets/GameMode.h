#pragma once

/*
* GameMode: FortGameModeAthena, BattleRoyaleGamePhaseLogic, FortKismetLibrary, SafeZone, PoiManager, SupplyDrop, Modifiers, SpecialActor
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::GameMode
{
	// ---- FortGameModeAthena: hooks
	inline constexpr uint64 HandleMatchHasStarted                 = 0x0; // 32.11: 0x9184E1C  void(AFortGameModeAthena*)
	inline constexpr uint64 FinishWorldInitialization             = 0x0; // 32.11: 0x918177C  void(AFortGameModeAthena*, AActor* WorldManager)
	inline constexpr uint64 OnPawnDeathNoRespawn                  = 0x0; // 32.11: 0x91886F8  void(AFortGameModeAthena*, AFortPlayerPawnAthena*)
	inline constexpr uint64 HandlePawnKilled                      = 0x0; // 32.11: 0x9186CF8  void(AGameModeBase*, AActor* Killer, AController*, AFortPawn*, FGameplayTagContainer*)

	// ---- FortGameModeAthena: patch sites
	inline constexpr uint64 ReadyToStartMatchPatch                = 0x0; // 32.11: 0x1AC2464  uint16 0x9090 (jump NOP)
	inline constexpr uint64 InitNopPatch                          = 0x0; // 32.11: 0x21CB85D  6x 0x90
	inline constexpr uint64 SpawnDefaultPawnForPatch              = 0x0; // 32.11: 0x6EDBF44  uint16 0x9090
	inline constexpr uint64 HandleStartingNewPlayerPatch          = 0x0; // 32.11: 0x1BED710  uint16 0x9090

	// ---- Net driver: Native::Engine::GetWorldContextFromWorld / CreateNetDriver_Local / SetWorld / InitListen (Offsets/Engine.h)

	// ---- Playlist, AI and level streaming
	inline constexpr uint64 SetAISettings                         = 0x0; // 32.11: 0x91891A4  void(AFortGameModeAthena*, UAthenaAISettings*)
	inline constexpr uint64 StartStreamingAdditionalPlaylistLevel = 0x0; // 32.11: 0x9A65E50  void(AFortGameStateAthena*, FName PackageName, bool bServerOnly)

	// ---- Map setup
	inline constexpr uint64 InitializePoiManager                  = 0x0; // 32.11: 0x927B760  void(AFortPoiManager*)
	inline constexpr uint64 UpdateCullDistanceServer              = 0x0; // 32.11: 0x94CD838  void(ABuildingActor*)
	inline constexpr uint64 InitializeMapInfo                     = 0x0; // 32.11: 0x918DD7C  AFortAthenaMapInfo*(AFortGameModeAthena*, AFortGameStateAthena*)
	inline constexpr uint64 InitializeFlightPath                  = 0x0; // 32.11: 0x9101F80  void(AFortAthenaMapInfo*, AFortGameStateAthena*, UFortGameStateComponent_BattleRoyaleGamePhaseLogic* (23.10: AFortGameModeAthena*), bool, double, float, float)

	// ---- Player join / elimination
	inline constexpr uint64 CopyGameMemberInfo                    = 0x0; // 32.11: 0x34B112C  FGameMemberInfo*(FGameMemberInfo* Dest, const FGameMemberInfo* Src)
	inline constexpr uint64 NotifyGameMemberAdded                 = 0x0; // 32.11: 0x27E12C0  void(AFortGameStateAthena*, uint8 SquadId, uint8 TeamIndex, FUniqueNetIdRepl*)
	inline constexpr uint64 RemoveFromAlivePlayers                = 0x0; // 32.11: 0x918B8D4  void(AFortGameModeAthena*, AFortPlayerControllerAthena*, AFortPlayerStateAthena* Killer, AFortPlayerPawnAthena*, UFortItemDefinition*, EDeathCause, char)

	// ---- Game phase (BattleRoyaleGamePhaseLogic in 32.11, AFortGameStateAthena / AFortGameModeAthena in 23.10)
	inline constexpr uint64 SetGamePhase                          = 0x0; // 32.11: 0xA6EFD34  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, EAthenaGamePhase)  (23.10: first arg AFortGameStateAthena*)
	inline constexpr uint64 BroadcastGamePhaseStepUpdatedEvent    = 0x0; // 32.11: 0x29D2A04  void(const UClass*, UObject* GameState, EAthenaGamePhaseStep*, UObject* Sender)
	inline constexpr uint64 SetSafeZoneState                      = 0x0; // 32.11: 0x29D24C8  void(AFortSafeZoneIndicator*, EFortSafeZoneState)
	inline constexpr uint64 ResetPlayerController                 = 0x0; // 32.11: 0x7113FD8  void(AFortPlayerControllerAthena*)  APlayerController::Reset
	inline constexpr uint64 UpdateGamePhaseStep                   = 0x0; // 32.11: 0x1E34990  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, float)
	inline constexpr uint64 SetSafeZoneLocations                  = 0x0; // 32.11: 0xA6F01CC  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, TArray<FVector>*)  (23.10: AFortGameModeAthena::SafeZoneLocations is an SDK field)
	inline constexpr uint64 GetPlayerBotsService                  = 0x0; // 32.11: 0x8F35808  UAthenaAIServicePlayerBots*(UWorld*)
	inline constexpr uint64 PlacePlayersInAircraft                = 0x0; // 32.11: 0x348143C  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*)  (23.10: AFortGameModeAthena*)

	// ---- FortKismetLibrary
	inline constexpr uint64 DestroyItemEntry                      = 0x0; // 32.11: 0x1BC5354  void(FFortItemEntry*)  ~FFortItemEntry

	// ---- FortPoiManager
	inline constexpr uint64 ProcessTagDeltaForController          = 0x0; // 32.11: 0x927FBB4  void(AFortPoiManager*, AFortPlayerControllerGameplay*, TArray<FGameplayTag>& Exited, TArray<FGameplayTag>& Entered)
	inline constexpr uint64 CanVisitPoi                           = 0x0; // 32.11: 0x9273890  bool(AFortPlayerControllerGameplay*)

	// ---- FortAthenaSupplyDrop
	inline constexpr uint64 GetSupplyDropSpawnData                = 0x0; // 32.11: 0x3E88E08  void(AFortAthenaSupplyDrop*, float& MinSpawnHeight, float& MaxSpawnHeight)

	// ---- AthenaSpecialActorComponent
	inline constexpr uint64 ConstructSpecialActorData             = 0x0; // 32.11: 0x9B8FEF0  FSpecialActorData*(FSpecialActorData*)
	inline constexpr uint64 DestroySpecialActorData               = 0x0; // 32.11: 0x90BC848  void(FSpecialActorData*)
	inline constexpr uint64 CopySlateBrush                        = 0x0; // 32.11: 0x19794CC  FSlateBrush*(FSlateBrush* Dest, const FSlateBrush* Src)
	inline constexpr uint64 CopyGameplayTagContainer              = 0x0; // 32.11: 0x1895304  FGameplayTagContainer*(FGameplayTagContainer* Dest, const FGameplayTagContainer* Src)
	inline constexpr uint64 AddActorToReplicationList             = 0x0; // 32.11: 0x9B926EC  int32(AFortSpecialActorReplicationInfo*, FSpecialActorData*)
	inline constexpr uint64 RemoveActorFromReplicationList        = 0x0; // 32.11: 0x9BA8168  void(AFortSpecialActorReplicationInfo*, FName SpecialActorID)

	// ---- SpecialEventScript
	inline constexpr uint64 SpecialEventScript_ActivatePhase      = 0x0; // 32.11: 0xC2AA930  void(ASpecialEventScript*, int32 IndexToActivate, float SequenceTimeOffset)
}

namespace VFT::GameMode
{
	inline constexpr uint32 NearbyActorsPerception_TickComponent  = 0x0; // 32.11: 0x7B   UActorComponent::TickComponent(float, ELevelTick, FActorComponentTickFunction*)
	inline constexpr uint32 SpecialActor_Activate                 = 0x0; // 32.11: 0x5A   UActorComponent::Activate(bool bReset)
	inline constexpr uint32 SpecialActor_Deactivate               = 0x0; // 32.11: 0x5B   UActorComponent::Deactivate()
	inline constexpr uint32 SpecialActor_OnUnregister             = 0x0; // 32.11: 0x69   UActorComponent::OnUnregister()
}

namespace Member::GameMode
{
	inline constexpr uint32 GameMode_bAllowJoinInProgress         = 0x0;   // 32.11: 0x1018 bool, cleared in StartAircraftPhase when the playlist allows join in progress
	inline constexpr uint32 MapDiscoverability_bDisabled          = 0x0;   // 32.11: 0x39C  bool on UFortControllerComponent_MapDiscoverability
	inline constexpr uint32 NearbyPerception_CachedAIDirector     = 0x0;   // 32.11: 0xB8   TWeakObjectPtr<AFortAIDirector> on UFortNearbyActorsPerceptionComponent

	// UE 5.1 FFastArraySerializer fields hidden in SDK padding (engine layout, same as Member::Quests)
	inline constexpr uint32 FastArraySerializer_IDCounter         = 0x50;
	inline constexpr uint32 FastArraySerializer_CachedNumItems    = 0xF8;  // + CachedNumItemsToConsiderForWriting at 0xFC
}
