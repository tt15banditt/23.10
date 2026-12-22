#pragma once

/*
* Quests: FortQuestManager, controller components (MapDiscoverability, TournamentStatsTracker), VictoryCrowns.
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::Quests
{
	// ---- FortQuestManager hooks / globals
	inline constexpr uint64 QueueStatEvent                        = 0x0; // 32.11: 0xA353AB8  void(UFortQuestManager*, EFortQuestObjectiveStatEvent, UObject*, FGameplayTagContainer* Target, * Source, * Context, FDataTableRowHandle*, FName, int32)
	inline constexpr uint64 BroadcastVerbMessage                  = 0x0; // 32.11: 0xA60BCB8  __int64(UObject* Author, FVerbMessageView*)
	inline constexpr uint64 DisablePartialQS1InNonCampaign        = 0x0; // 32.11: 0x12F01AA8 uint8** (cvar fort.DisablePartialQS1InNonCampaign)

	// ---- FortQuestManager natives
	inline constexpr uint64 ReapplyPendingChanges                 = 0x0; // 32.11: 0xA357B90  void(UFortQuestManager*)
	inline constexpr uint64 GetSubjectTags                        = 0x0; // 32.11: 0x30DB558  void(UObject*, FGameplayTagContainer*)  (fallback: IGameplayTagAssetInterface)
	inline constexpr uint64 SetSubject                            = 0x0; // 32.11: 0x30DB38C  void(FSubjectTagsPair*, UObject*)
	inline constexpr uint64 GetProductTag                         = 0x0; // 32.11: 0x9D70C74  FGameplayTag*(FGameplayTag* Out, UObject* Context)
	inline constexpr uint64 IsCompatibleWithProduct               = 0x0; // 32.11: 0xA3396D8  bool(UFortQuestItemDefinition*, UObject*, FGameplayTag*)
	inline constexpr uint64 IsObjectiveInStage                    = 0x0; // 32.11: 0xA338C04  bool(FFortMcpQuestObjectiveInfo*, int32 Stage, UFortQuestItemDefinition*)
	inline constexpr uint64 DoesObjectiveStatHandleMatch          = 0x0; // 32.11: 0x21ECF80  bool(FDataTableRowHandle*, FDataTableRowHandle*)
	inline constexpr uint64 DoesObjectiveMatchStatEvent           = 0x0; // 32.11: 0xA32D6F0  bool(FFortMcpQuestObjectiveInfo*, FFortQuestStatEvent*, FString* Context)
	inline constexpr uint64 GetVerbContextTags                    = 0x0; // 32.11: 0x30DB518  void(UObject*, FGameplayTagContainer*)
	inline constexpr uint64 SetVerbAuthor                         = 0x0; // 32.11: 0x30DB374  void(FVerbMessage*, UObject*)
	inline constexpr uint64 ConstructStatEvent                    = 0x0; // 32.11: 0xA3B65C0  FFortQuestStatEvent*(FFortQuestStatEvent*, Type, UObject*, Tags* x3, FDataTableRowHandle*, FName, int32, FGuid*)
	inline constexpr uint64 DestroyStatEvent                      = 0x0; // 32.11: 0x925181C  void(FFortQuestStatEvent*)
	inline constexpr uint64 BroadcastStatEvent                    = 0x0; // 32.11: 0x5B6C24C  void(void* Delegate, FFortQuestStatEvent*, void*)
	inline constexpr uint64 SendStatEventWithTags                 = 0x0; // 32.11: 0xA356B68  void(UFortQuestManager*, Type, UObject*, Tags* Target, * Source, * Context, int32)  (fallback: SendCustomStatEventWithTags UFunction)
	inline constexpr uint64 ProcessPendingStatEvents              = 0x0; // 32.11: 0xA353748  FFortQuestSaveRequest*(UFortQuestManager*)
	inline constexpr uint64 HandleQuestUpdate                     = 0x0; // 32.11: 0xA34FE2C  void(UFortQuestManager*, uint8* Result, int32 SaveId)

	// ---- MCP request plumbing (quest manager -> FDedicatedServerUrlContext)
	inline constexpr uint64 AllocateDelegateInstance              = 0x0; // 32.11: 0x27E8A98  uint8*(int32 Size, FNativeDelegate*)
	inline constexpr uint64 ConstructQuestManagerDelegateInstance = 0x0; // 32.11: 0xA3410AC  void(uint8* Instance, UFortQuestManager*)
	inline constexpr uint64 DestroyDelegate                       = 0x0; // 32.11: 0x16E0B28  void(FNativeDelegate*)
	inline constexpr uint64 ConstructDedicatedServerUrlContext    = 0x0; // 32.11: 0x1AC3E9C  void(FDedicatedServerUrlContext*, FNativeDelegate*)
	inline constexpr uint64 DestroyUrlContext                     = 0x0; // 32.11: 0x4B78DC0  void(FDedicatedServerUrlContext*)
	inline constexpr uint64 AddUObject                            = 0x0; // 32.11: 0x7FBBC00  void(void* MulticastDelegate, uint64* Handle, UObject*, void(*)(AFortPlayerControllerAthena*, const FAthenaRewardResult&))

	// ---- TournamentStatsTracker
	inline constexpr uint64 FindTournamentSession                 = 0x0; // 32.11: 0xA108D5C  FSharedRef*(UFortTournamentManager*, FSharedRef* Out, const FString* EventId, const FString* WindowId)
	inline constexpr uint64 GetEventTemplate                      = 0x0; // 32.11: 0xA10F858  FSharedRef*(void* Session, FSharedRef* Out)
	inline constexpr uint64 GetPlacementPointsChange              = 0x0; // 32.11: 0xA111848  int32(void* Template, void*, int32 OldPlace, int32 NewPlace)
	inline constexpr uint64 SharedRefDestructor                   = 0x0; // 32.11: 0x14EAAD8  void(FSharedRef*)

	// ---- VictoryCrowns
	inline constexpr uint64 CurrentPlaylistSupportsVictoryCrowns  = 0x0; // 32.11: 0xC818DD4  bool(void* Component + Member VictoryCrowns_PlaylistSupport)  (fallback: DoesDataTableRowExist)
	inline constexpr uint64 GetSingleItemInstanceByTemplate       = 0x0; // 32.11: 0xAD8AE1C  UFortVictoryCrownAccountItem*(UFortMcpProfile*, const FStringView* TemplateId)
	inline constexpr uint64 VictoryCrowns_CacheAccountDataEnabled = 0x0; // 32.11: 0x12C67B50 bool
	inline constexpr uint64 VictoryCrowns_AwardsEnabled           = 0x0; // 32.11: 0x12C67B51 bool
	inline constexpr uint64 VictoryCrowns_InitialGrantEnabled     = 0x0; // 32.11: 0x12C67B52 bool
	inline constexpr uint64 VictoryCrowns_RoyalRoyaleEmoteEnabled = 0x0; // 32.11: 0x12C67B53 bool
}

namespace VFT::Quests
{
	inline constexpr uint32 VictoryCrowns_BeginPlay               = 0;   // 32.11: 0x78  UActorComponent::BeginPlay
	inline constexpr uint32 GameState_UpdateMatchAbandonState     = 0;   // 32.11: 0xC6 on UFortGameStateComponent_BattleRoyaleGamePhaseLogic (void(This, AFortPlayerStateAthena*)); 23.10 phase logic is on AFortGameStateAthena
}

namespace Member::Quests
{
	inline constexpr uint32 RegisteredPlayerInfo_PlayerController = 0;     // 32.11: 0x21C  TWeakObjectPtr<AController> in UFortRegisteredPlayerInfo
	inline constexpr uint32 McpProfile_OnAthenaRewardResult       = 0;     // 32.11: 0x4E8  multicast delegate (const FAthenaRewardResult&) on UFortMcpProfileAthena
	inline constexpr uint32 QuestManagerComponentAthena_OnXPEvent = 0;     // 32.11: 0x3E8  TArray<FScriptDelegate>
	inline constexpr uint32 QuestManagerComponentAthena_OnXpUpdated = 0;   // 32.11: 0x3F8  TArray<FScriptDelegate>
	inline constexpr uint32 QuestManager_OnStatEvent              = 0;     // 32.11: 0x140  stat event delegate passed to BroadcastStatEvent
	inline constexpr uint32 GameModeAthena_EventTournamentIds     = 0;     // 32.11: 0xE78  FEventTournamentIds
	inline constexpr uint32 VictoryCrowns_PlaylistSupport         = 0;     // 32.11: 0xA8   arg of CurrentPlaylistSupportsVictoryCrowns
	inline constexpr uint32 VictoryCrowns_bGrantOnExitAircraft    = 0;     // 32.11: 0x132  bool

	// UE 5.1 FFastArraySerializer, derived from the SDK (ArrayReplicationKey 0x54, DeltaFlags 0x100)
	inline constexpr uint32 FastArraySerializer_IDCounter         = 0x50;
	inline constexpr uint32 FastArraySerializer_CachedNumItems    = 0xF8;  // + CachedNumItemsToConsiderForWriting at 0xFC
}
