#pragma once

/*
* FortniteAI: player bots (Phoebe), bot controller, navigation, AI system.
* The "Phoebe" values came from the 23.10 Augment bot files, but that code targeted a different 23.10 exe:
* none of its RVAs is a function start in FortniteClient-Win64-Shipping.exe CL-23443094. The bot flow natives were
* found again in this exe (comments say how); the Phoebe entries still at 0 are not found yet.
* Every other entry is 0 (not found for 23.10 yet) and carries its 32.11 value and signature.
*/

namespace Native::FortniteAI
{
	// ---- Bot flow natives. The Phoebe (Augment) RVAs did not fit FortniteClient-Win64-Shipping.exe CL-23443094 (2026-12-21);
	// entries marked "Found in CL-23443094" were located in this exe from log strings, the native table and vtables. The rest stay 0.
	inline constexpr uint64 InitializeServices            = 0xA217290; // Found in CL-23443094: logs "Creating %d AI Services", calls CreateService per class, appends to Manager+0x50. (Phoebe had 0x9BFFC74.) UAthenaAIServiceManager::InitializeServices(Manager, TArray<UClass*>*, Outer)
	inline constexpr uint64 CreateService                 = 0xA2171A0; // Found in CL-23443094: logs "Creating AI Service of class %s". (Phoebe had 0x9BFFAB4.) UAthenaAIServiceManager::CreateService(Manager, Class)
	inline constexpr uint64 StartServiceManager           = 0xA21E8A0; // Found in CL-23443094: UAthenaAIServiceManager::InitializeServices(): logs "Initializing %d AI Services", calls service vtable slot 86 (Start) on each; the game calls it right after InitializeServices. Only uses rcx. (Phoebe had 0x9C09748.) UAthenaAIServiceManager::Start(Manager, nullptr, nullptr)
	inline constexpr uint64 GetAISpawnerService           = 0xA21BD38; // Found in CL-23443094: World->AISystem (+0x160) cast to UFortAISystem, returns +0x1D8; StartSpawning (0xA22C0CC) calls it and logs "no AI Spawner around!" on null. (Phoebe had 0x9C1FF84.) GetAISpawnerService(World)
	inline constexpr uint64 MakeSpawnerDataInstance       = 0xA1DA7AC; // Found in CL-23443094: GetDefaultObject(Class) then NewObject<UFortAthenaAISpawnerDataComponentList>(Outer) filled by the CDO; StartSpawning calls it per plan entry, OnStart (0xA22229C) for Service+0x80. (Phoebe had 0x9BBB088.) (SpawnerDataClass, Outer)
	inline constexpr uint64 EnqueueSpawn                  = 0xA229984; // Found in CL-23443094: StartSpawning calls it once per bot and stores the returned request id; returns -1 without a world. Only the 6th argument (bool) is read. (Phoebe had 0x9C219B0.) (SpawnerService, DataInstance, FTransform*, Delegate*, int32, char)
	inline constexpr uint64 WaitForMatchAssignmentReady   = 0xA22F144; // Found in CL-23443094: flow step named "WaitForMatchAssignmentReady"; writes Service+0xC70. Real signature is (Service, FlowHandle*). (Phoebe had 0x9C1A6DC.) PlayerBots flow step
	inline constexpr uint64 StartPlayerBotsSpawningFlow   = 0xA22BD08; // Found in CL-23443094: PlayerBots vtable slot 89; builds the ":PlayerBotsSpawningFlow" flow and stores it at Service+0xB40. (Phoebe had 0x9C17338.) UAthenaAIServicePlayerBots::StartPlayerBotsSpawningFlow
	inline constexpr uint64 PlayerBotsSpawnStep           = 0xA22C0CC; // Same function as PlayerBots_StartSpawning below. (Phoebe had 0x9C176E0.) native spawn step (reads CachedMMRSpawningInfo), reference only
	inline constexpr uint64 OnPawnAISpawned               = 0xA0C09B8; // Found in CL-23443094: logs "AFortAthenaAIBotController::OnPawnAISpawned"; rcx is the controller interface at +0x3C0, rdx the AFortAIPawn. (Phoebe had 0x9AA3F74.) AFortAthenaAIBotController::OnPawnAISpawned
	inline constexpr uint64 OnPossesedPawnDied            = 0xA0C150C; // Found in CL-23443094: called by execOnPossesedPawnDied (0xA0D9718, from the native table); logs "OnPossesedPawnDied(): [%s] killed by". (Phoebe had 0x9AA4AC4.) AFortAthenaAIBotController::OnPossesedPawnDied
	inline constexpr uint64 GetCosmeticLoadout            = 0x0; // Phoebe 0x9BC5E18 is NOT a function start in CL-23443094 (other build). FortAthenaAISpawnerDataComponent_CosmeticLoadout GetLoadout
	inline constexpr uint64 GetInventoryOwnerInterfaceClass = 0x0; // Phoebe 0x22CA054 is NOT a function start in CL-23443094 (other build). UFortInventoryOwnerInterface::StaticClass
	inline constexpr uint64 FindWeaponTypeForStats        = 0x0; // Phoebe 0x0F330E8 is NOT a function start in CL-23443094 (other build). (const UFortItemDefinition*) -> uint8
	inline constexpr uint64 GetSquadLeader                = 0xA0B8340; // Found in CL-23443094: logs "No AFortPlayerStateAthena / No FortGameStateAthena in AFortAthenaAIBotController::GetSquadLeader()". (Phoebe had 0x9A9B96C.) AFortAthenaAIBotController::GetSquadLeader(Controller) -> AController*

	// ---- AthenaAIServicePlayerBots (32.11 values; the ones with a 23.10 value were found in CL-23443094)
	inline constexpr uint64 PlayerBots_IsBotEnabled              = 0x0; // 32.11: 0xA8D2534  bool(UWorld*, bool)
	// 23.10: the "StartSpawning" step of ":PlayerBotsSpawningFlow" (StartPlayerBotsSpawningFlow 0xA22BD08 binds it last); logs
	// "StartSpawning requested %d player bots to spawn on%s island." and calls vtable slot 0x5D (OnAllBotsSpawned) when it queued none.
	// The flow's "InitializeMMRInfos" step is the shared ret stub 0xD588B0 in this client build, so the plan is ours alone. 32.11: 0xA8E2FDC
	inline constexpr uint64 PlayerBots_StartSpawning             = 0xA22C0CC; // void(UAthenaAIServicePlayerBots*, void* FlowNode)
	inline constexpr uint64 PlayerBots_OnAllBotsSpawned          = 0xA2206D8; // 23.10: PlayerBots vtable 0xAB9CC10 slot 0x5D; logs "initialization step: OnAllBotsSpawned". 32.11: 0xA8D5C90  void(UAthenaAIServicePlayerBots*)
	inline constexpr uint64 PlayerBots_UnpauseWarmupFailSafe     = 0x0; // 32.11: 0xA8E47EC  void(UAthenaAIServicePlayerBots*)
	inline constexpr uint64 PlayerBots_AssignBotTeam             = 0x0; // 32.11: 0xA8C41F8  void(UAthenaAIServicePlayerBots*, AFortAthenaAIBotController*, AFortTeamInfo*, uint8)
	inline constexpr uint64 PlayerBots_ComputePOISquadRepartition = 0x0; // 32.11: 0xA8C8C44  void(UAthenaAIServicePlayerBots*)
	inline constexpr uint64 MMRSpawningInfo_DestructItems        = 0x0; // 32.11: 0xA8BF504  void(FMMRSpawningInfo*, int32)
	inline constexpr uint64 GameState_FindOrAddPlayerGroup       = 0x0; // 32.11: 0x27E13F8  void*(void* GroupMap, uint32 Id)
	inline constexpr uint64 GameState_AddToPlayerGroup           = 0x0; // 32.11: 0x27E144C  void(void* Group, APlayerState*)
	inline constexpr uint64 GameState_BroadcastGroupMemberAdded  = 0x0; // 32.11: 0x33C14A0  void(void* Event, uint8 SquadId, uint8 TeamIndex, APlayerState*)
	inline constexpr uint64 FetchPlayerBotNameAndID_PatchSite    = 0x0; // 32.11: 0xA771812  15-byte patch inside the bot name setup, rel32 call at +9
	inline constexpr uint64 QosInterface_Get                     = 0x0; // 32.11: 0x2C7E224  void**(void** OutSharedRef)
	inline constexpr uint64 QosInterface_GetRegionId             = 0x0; // 32.11: 0x2C7E040  FString*(void* Qos, FString* Out)
	inline constexpr uint64 QosInterface_Release                 = 0x0; // 32.11: 0x14EAAD8  void(void** SharedRef)

	// ---- AFortAthenaAIBotController (32.11, not found for 23.10)
	inline constexpr uint64 BotController_FinishPendingRespawn   = 0x0; // 32.11: 0xA795818  void(AFortAthenaAIBotController*)
	inline constexpr uint64 BotController_RespawnPlayerAfterDeath = 0x0; // 32.11: 0xA794F88  void(Controller, const FVector*, const FRotator*, float, bool)
	inline constexpr uint64 BotController_RestartBot             = 0x0; // 32.11: 0xA795F38  bool(Controller, AActor* StartSpot, const FVector*)
	inline constexpr uint64 BotController_ApplyCosmeticLoadout   = 0x0; // 32.11: 0xA7713DC  void(Controller, void* CosmeticLoadout)
	inline constexpr uint64 BotController_DropInventoryItems     = 0x0; // 32.11: 0xA778D28  void(Controller, AFortPawn*)
	inline constexpr uint64 BotController_DropLootOnDeath        = 0x0; // 32.11: 0xA778F28  void(Controller, AFortPawn*)
	inline constexpr uint64 BotController_OnPawnDied             = 0x0; // 32.11: 0xA78E59C  void(Controller, AFortPawn*, float, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AActor*)
	inline constexpr uint64 BotController_HandlePickupPostSpawnOnDeath = 0x0; // 32.11: 0xA785A00  void(AActor*, AFortPickup*, int32)
	inline constexpr uint64 PlayerState_ApplyCharacterCustomization = 0x0; // 32.11: 0xA2C731C  void(APlayerState*, AFortPawn*, bool)
	inline constexpr uint64 Item_ShouldAlwaysDropOnDeathOrLogout = 0x0; // 32.11: 0x9206ADC  bool(UFortWorldItem*, bool)
	inline constexpr uint64 Item_ShouldDropOrDestroyByItemType   = 0x0; // 32.11: 0x9206B68  void(AController*, UFortWorldItemDefinition*, bool*, bool*)
	inline constexpr uint64 ItemDefinition_GetPickupComponentData = 0x0; // 32.11: 0x1BC59A8  FFortItemComponentData_Pickup*(UFortWorldItemDefinition*)
	// 23.10: UFortControllerComponent_Aircraft::EnterAircraft (logs "EnterAircraft: %s", returns at once when CurrentAircraft (+0xB8) is set,
	// has its own AFortAthenaAIBotController branch). Without it the bots were never put on the bus: they stayed on the warmup island,
	// which the island setup unloads when the bus starts, and fell out of the world. 32.11: 0x965F1E0
	inline constexpr uint64 AircraftComponent_EnterAircraft      = 0x844A2BC; // void(UFortControllerComponent_Aircraft*, AFortAthenaAircraft*)
	// 23.10: UFortControllerComponent_Aircraft::KickFromAircraft, the impl the "KickFromAircraft" exec (0x845BACC) jumps to. Real code here, unlike
	// ServerAttemptAircraftJump_Implementation (vtable 0xABC6938 slot 0xA2 = ret stub): a FortAthenaAIBotController leaves through 0xA0BF6A4. 32.11: 0x9667574
	inline constexpr uint64 AircraftComponent_KickFromAircraft   = 0x844F280; // void(UFortControllerComponent_Aircraft*)

	// ---- Cosmetics (32.11, not found for 23.10)
	inline constexpr uint64 ItemDefinition_HasItemTrait          = 0x0; // 32.11: 0x1BC5A54  bool(UObject*, const FGameplayTag*)
	inline constexpr uint64 Pawn_SetBaseCosmeticLoadout          = 0x12701BC; // 23.10: AFortPlayerPawn's base loadout setter: returns if unchanged, else BaseCosmeticLoadout (+0x2928, Net/RepNotify) = Loadout, rebuilds and applies the parts (0x1672344), sets +0x2E08. Only player/preview code calls it, nothing for bots.  void(AFortPlayerPawn*, const FFortAthenaLoadout*, bool)
	inline constexpr uint64 AthenaLoadout_Assign                 = 0x140A0DC; // 23.10: FFortAthenaLoadout::operator= (the GetLoadout wrapper 0xA1E0C24 copies its result with it). 32.11: 0x25D58A0  FFortAthenaLoadout*(FFortAthenaLoadout*, const FFortAthenaLoadout*)

	// ---- AI loot service (32.11, not found for 23.10)
	inline constexpr uint64 ServiceLoot_RegisterPickupLootInOctree = 0x0; // 32.11: 0xA8DD2D0  void(UAthenaAIServiceLoot*, AFortPickup*)
	inline constexpr uint64 ServiceLoot_RegisterChestLootInOctree  = 0x0; // 32.11: 0xA8DCEA4  void(UAthenaAIServiceLoot*, ABuildingContainer*, uint8 bSearched)

	// ---- FortAthenaBTService_PickUpLoot (32.11, not found for 23.10)
	inline constexpr uint64 InteractionType_Construct            = 0x0; // 32.11: 0x9A90180  FInteractionType*(FInteractionType*, AFortPlayerPawn*, ETInteractionType)
	inline constexpr uint64 Pickup_FlyToPlayer                   = 0x0; // 32.11: 0x9CD3254  void(AFortPickup*, AFortPlayerPawn*)
	inline constexpr uint64 PickUpLoot_CreateObserverDelegate    = 0x0; // 32.11: 0xA988A14  void*(void* Out, Service, void* Method, UBehaviorTreeComponent**)
	inline constexpr uint64 Blackboard_RegisterObserver          = 0x0; // 32.11: 0x773699C  void*(UBlackboardComponent*, uint64* Handle, uint16 KeyId, UObject*, void* Delegate)

	// ---- Navigation cache (32.11, not found for 23.10)
	// 23.10: UAthenaNavSystem::RemoveNavigationLocks. Only AFortGameSessionDedicatedAthena calls it (0x8968B38, logs "Removing navigation locks"),
	// and this server has no dedicated game session ("GameSessionId <NoGameSession>"), so the initial navigation build lock was never released:
	// no navmesh was ever built and the bots could not move. Does nothing unless its own lock bit (+0x360 bit 0) is set. 32.11: 0xA8049B4
	inline constexpr uint64 AthenaNavSystem_RemoveNavigationLocks = 0xA169F9C; // void(UAthenaNavSystem*)
	inline constexpr uint64 AthenaNavSystem_OnInitialPlaylistLoad = 0x0; // 32.11: 0xA7F6094  void(UNavigationSystemV1*)
	// 23.10: UNavigationSystemV1::RemoveNavigationBuildLock (logs "RemoveNavigationBuildLock WasLocked=%s IsLocked=%s"): clears Flags from
	// NavBuildingLockFlags (+0x400) and rebuilds when the last lock goes and RebuildAction is 0 (Rebuild). Its counterpart AddNavigationBuildLock is 0x2BA05D0.
	inline constexpr uint64 NavigationSystem_RemoveNavigationBuildLock = 0x9EC5D38; // void(UNavigationSystemV1*, uint8 Flags, int32 RebuildAction)
	inline constexpr uint64 RecastNavMesh_OnNavAreaEvent         = 0x0; // 32.11: 0x76CEB84  void(ARecastNavMesh*, const UClass*, int32 Event)
	inline constexpr uint64 RecastNavMeshDataChunk_Serialize     = 0x0; // 32.11: 0x771ACA0  void(URecastNavMeshDataChunk*, FArchive*, int32 Version)
	inline constexpr uint64 RecastNavMeshDataChunk_AttachTiles   = 0x0; // 32.11: 0x7703F98  TArray<uint64>*(Chunk, TArray<uint64>*, ARecastNavMesh*, bool, bool)
	inline constexpr uint64 RecastNavMesh_MarkEmptyTileCacheLayers = 0x0; // 32.11: 0x76F1BC8  void(ARecastNavMesh*, int32 X, int32 Y)
	inline constexpr uint64 FortniteMainVersionGuid              = 0x0; // 32.11: 0xF230510  global FGuid (16 bytes)

	// ---- Matchmaking / cvars (32.11 globals, not found for 23.10)
	inline constexpr uint64 Matchmaking_bHasMMR                  = 0x0; // 32.11: 0x130DCA9A  bool
	inline constexpr uint64 Matchmaking_MMR                      = 0x0; // 32.11: 0x12C5D8A4  int32
	inline constexpr uint64 PlayerBots_MaxSpawnAmount            = 0x0; // 32.11: 0x12C6281C  int32 cvar
	inline constexpr uint64 PlayerBots_ForcedSpawnAmount         = 0x0; // 32.11: 0x12C62824  float cvar
}

namespace VFT::FortniteAI
{
	// ---- Phoebe 23.10
	inline constexpr uint32 StartService                  = 86;   // Verified in CL-23443094: UAthenaAIServicePlayerBots vtable 0xAB9CC10 slot 86 (0xA2216E8) ends in UAthenaAIService start 0xA22B498 ("AI Service '%s' started.", sets Flags bit 0, calls OnStart slot 87). UAthenaAIService::Start (service vtable)
	// Verified in CL-23443094: the bot's IFortInventoryOwnerInterface sits at controller+0x3D0 (vtable 0xC739210). UFortAthenaAISpawnerDataComponent_InventoryBase::OnSpawned
	// (0xA1EE6C4) calls slot 2 (has inventory: Inventory at +0x7B8 has begun play), then slot 3 (create), then slot 4 (initialize with the item list).
	// Slot 3 is "xor al,al; ret" (0x1299B30) in this client build, so it logged "Can't create/initialize inventory on AI" and bots had no items.
	// Slot 4 (0xA0BBFEC) is real code but only resets the slots and blackboard: its item grant is compiled out.
	inline constexpr uint32 InventoryOwner_CreateInventory     = 3;    // bool(void* Interface)
	inline constexpr uint32 InventoryOwner_InitializeInventory = 4;    // void(void* Interface, TArray<FItemAndCount>*)
	inline constexpr uint32 InventoryBase_GetInventoryItems    = 0; // Phoebe index 0x5A is from another build, unverified for CL-23443094. FortAthenaAISpawnerDataComponent_InventoryBase

	// ---- 32.11, not found for 23.10
	inline constexpr uint32 InventoryOwner_RemoveInventoryItem = 0; // 32.11: 0x3D  bool(void* Interface, FGuid&, int32, bool, bool)
	inline constexpr uint32 PlayerBots_OnPlaylistLoaded         = 0; // 32.11: 0x59  void(UAthenaAIServicePlayerBots*)
	inline constexpr uint32 PlayerBots_GetPlaylistMaxPlayerCount = 0; // 32.11: 0x64  int32(UAthenaAIServicePlayerBots*)
	inline constexpr uint32 PlayerPawnAthena_PrepareWarmupUnspawn = 0; // 32.11: 0x271  void(AFortPlayerPawnAthena*, bool)
	inline constexpr uint32 NavigationSystem_SpawnMissingNavData = 0; // 32.11: 0x92  void(UNavigationSystemV1*)
	// Verified in CL-23443094 on the UFortAthenaAISpawnerDataComponent_CosmeticLibrary vtable 0xB2E0808 (shared by BP_AISpawnerComp_Library_Phoebe_C):
	// slot 0x58 is UFortAthenaAISpawnerDataComponent_AIBotCosmeticBase::OnSpawned (0xA1E9374, logs "there is no Character in the cosmetic loadout!");
	// the GetDances exec (0xA1F49D8) calls slot 0x5C and the GetLoadout exec (0xA1F4FBC) calls slot 0x5F. Both are the shared ret stub 0xD588B0 in
	// this client build, which is why every bot spawned without a Character. They must be swapped in the vtable: hooking the stub's address would
	// hook every compiled-out function at once.
	inline constexpr uint32 CosmeticLibrary_OnSpawned           = 0x58; // 32.11: 0x5B  void(Component, APawn*)
	inline constexpr uint32 CosmeticLibrary_GetDances           = 0x5C; // 32.11: 0x5F  void(Component, TArray<UAthenaDanceItemDefinition*>*, AFortAthenaAIBotController*)
	inline constexpr uint32 CosmeticLibrary_GetLoadout          = 0x5F; // void(Component, FFortAthenaLoadout* Out) (GetLoadout_Implementation)
	inline constexpr uint32 AIBotConversation_ApplyToPawn       = 0; // 32.11: 0x5B  uint64(Component, APawn*)
	inline constexpr uint32 PatrolPath_BeginPlay                = 0; // 32.11: 0x74  void(AFortAthenaPatrolPath*)
	inline constexpr uint32 PickUpLoot_OnBecomeRelevant         = 0; // 32.11: 0x63  void(Service, UBehaviorTreeComponent*, uint8*)
	inline constexpr uint32 InteractInterface_ServerInteract    = 0; // 32.11: 0x15  bool(void* Interface, FInteractionType*)
	inline constexpr uint32 RuntimeParametersProvider_GetClasses = 0; // 32.11: 0x2   void(void* Provider, TArray<UClass*>*)
	inline constexpr uint32 RuntimeParametersProvider_Fill      = 0; // 32.11: 0x3   int32(void* Provider, UObject*, int32 SkillLevel, int32)
	inline constexpr uint32 BotSkillSet_GetDigestedClass        = 0; // 32.11: 0x59  UClass**(UObject* SkillSet, UClass** Out)
	inline constexpr uint32 RuntimeParameters_ApplySkillSet     = 0; // 32.11: 0x59  void(UObject* Params, int32 SkillLevel, UObject* SkillSet)
	inline constexpr uint32 RecastNavMesh_OnTilesAttached       = 0; // 32.11: 0x119 void(ARecastNavMesh*, TArray<uint64>*)
	inline constexpr uint32 RecastNavMesh_BuildChunk            = 0; // 32.11: 0xEC  void(ARecastNavMesh*, FBox*, ANavigationDataChunkActor*, FBox*)
	inline constexpr uint32 NavDataGenerator_RebuildAll         = 0; // 32.11: 0x1   void(FNavDataGenerator*)
	inline constexpr uint32 NavDataGenerator_CancelBuild        = 0; // 32.11: 0x3   void(FNavDataGenerator*)
	inline constexpr uint32 Archive_GetCustomVersions           = 0; // 32.11: 0xB   FArchive::GetCustomVersions
	inline constexpr uint32 Archive_Serialize                   = 0; // 32.11: 0x2E  FArchive::Serialize(void*, int64)
}

namespace Member::FortniteAI
{
	// ---- Phoebe 23.10
	inline constexpr uint32 World_AISystem                     = 0x150; // UWorld::AISystem (the 23.10 SDK says 0x160; SDK field is tried first)
	inline constexpr uint32 AISystem_AIServiceManager          = 0x1E0; // UFortAISystem::AIServiceManager
	inline constexpr uint32 AIServiceManager_AIServices        = 0x50;
	inline constexpr uint32 AIService_Flags                    = 0x70;  // bit 0 = started
	inline constexpr uint32 PlayerBots_SpawningFlow            = 0xB40; // flow handle, non-null once the flow started
	inline constexpr uint32 PlayerBots_ConnectedPlayers        = 0xC70;
	inline constexpr uint32 PlayerBots_SpawnRequests           = 0xC58; // TArray<int32> of spawner request ids, reset and filled by StartSpawning (0xA22C0CC); its Num (+0xC60) is the "requested %d" it logs
	inline constexpr uint32 MMRSpawningInfo_SpawningInfos      = 0x20;  // TArray<FMMRSpawningInfo> inside CachedMMRSpawningInfo
	inline constexpr uint32 MMRSpawningInfo_ElementSize        = 0x28;  // +0x00 Skill, +0x04 Weight, +0x08 NumBots, +0x10 AISpawnerData
	inline constexpr uint32 MMRSpawningInfo_Weight             = 0x4;
	inline constexpr uint32 MMRSpawningInfo_NumBots            = 0x8;
	inline constexpr uint32 MMRSpawningInfo_AISpawnerData      = 0x10;
	inline constexpr uint32 BotInventoryInfo_ItemType          = 0x10;  // FFortBotInventoryInfo native tail
	inline constexpr uint32 BotInventoryInfo_WeaponType        = 0x11;

	// ---- 32.11, not found for 23.10
	inline constexpr uint32 MMRSpawningInfo_BracketLow         = 0; // 32.11: 0x8   int32 in FMMRSpawningPlayerBotsRuntimeInfo
	inline constexpr uint32 MMRSpawningInfo_BracketHigh        = 0; // 32.11: 0xC   int32
	inline constexpr uint32 MMRSpawningInfo_TotalWeight        = 0; // 32.11: 0x30  int32
	inline constexpr uint32 MMRSpawningInfo_TotalAmountToSpawn = 0; // 32.11: 0x34  int32
	inline constexpr uint32 PlayerBots_SelectedMMRRow          = 0; // 32.11: 0xE00 FMMRSpawningBracketBotDataTableRow*
	inline constexpr uint32 PlayerBots_WarmupFailSafeTimer     = 0; // 32.11: 0xE40 FTimerHandle
	inline constexpr uint32 BotController_PendingRespawn       = 0; // 32.11: 0xC68 non-null while a respawn is pending
	inline constexpr uint32 AircraftComponent_bJumped          = 0; // 32.11: 0x140 bool
	inline constexpr uint32 GameState_TeamGroups               = 0; // 32.11: 0x1A30
	inline constexpr uint32 GameState_SquadGroups              = 0; // 32.11: 0x1A68
	inline constexpr uint32 GameState_GroupMemberAddedEvent    = 0; // 32.11: 0x1C60
	inline constexpr uint32 PickUpLoot_InteractionStatusKeyId  = 0; // 32.11: 0x88  uint16 blackboard key id
	inline constexpr uint32 RecastNavMesh_GenerationParams     = 0; // 32.11: 0x514 (0x54 bytes)
	inline constexpr uint32 RecastNavMesh_TileParams           = 0; // 32.11: 0x570 (0x28 bytes)
	inline constexpr uint32 NavigationData_Generator           = 0; // 32.11: 0x368 FNavDataGenerator*
	inline constexpr uint32 RecastNavMesh_Impl                 = 0; // 32.11: 0x750 FPImplRecastNavMesh*
	inline constexpr uint32 NavigationSystem_CustomLinks       = 0; // 32.11: 0x470 TSet of custom link ids
	inline constexpr uint32 NavigationSystem_InitialLockFlags  = 0x360; // 23.10: bit 0 set with the Athena build lock (0xA069490 adds lock 0x20 and sets it), RemoveNavigationLocks (0xA169F9C) only acts while it is set. 32.11: 0x3C8 bit 0 = initial lock active
	inline constexpr uint32 NavigationSystem_BuildLockFlags    = 0x400; // 23.10: UNavigationSystemV1::NavBuildingLockFlags (uint8; 8 = InitialLock, which UAthenaNavSystem::IsInitialNavigationLockActive tests, 0x20 = Custom)
	inline constexpr uint32 AthenaNavSystem_PlaylistLoadPending = 0; // 32.11: 0x18C8
	inline constexpr uint32 NavDataChunk_NavigationDataName    = 0; // 32.11: 0x28 FName
	inline constexpr uint32 RecastNavMeshDataChunk_NumTiles    = 0; // 32.11: 0x38 int32
}
