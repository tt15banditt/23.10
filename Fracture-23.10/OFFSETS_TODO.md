# Fracture 23.10: offsets to find in IDA

Every native address, vtable index and raw member offset the server uses lives in `Offsets/<Area>.h`.
- **0 means "not found yet".** The hook, patch or call using it is skipped at runtime with a line like
  `[Fracture] X skipped at file:line (23.10 offset not set in Offsets/)`, and a fallback runs where one exists.
- **Each entry's comment shows the 32.11 value and signature.** Find the same function in the 23.10 binary (IDA + the `.idmap` in `SDK/IDAMappings`), then put the **RVA** (address − image base) in the header.
- **VFT entries are vtable indices, not RVAs.** Member entries are byte offsets.
- **The Phoebe (Augment) addresses do not fit your exe.** Every Phoebe RVA was checked against the function table (`.pdata`) of `FortniteClient-Win64-Shipping.exe` CL-23443094, and none of them is the start of a function: that code was built for a different 23.10 exe. They are 0 now (their comments keep the old value). Phoebe's member offsets for actor classes were also 0x10 lower than this SDK's (e.g. World→AISystem 0x150 vs SDK 0x160); prefer the SDK.
- **Found directly in your exe (in `SDK/SDK/Basic.hpp`):** `Realloc` 0x8E8838C (FMemory::Realloc), `GetInterfaceAddress` 0xDA1BCC (UObject::GetInterfaceAddress), `Step` 0xE7D0F0 (FFrame::Step). Each was matched by pattern and its instructions read to confirm.
- **Checking an address you found:** it should be a function start in the exe's `.pdata` table. A mid-function address crashes the game as soon as it is hooked or called. Small leaf functions such as `FFrame::Step` have no `.pdata` entry, so for those, check the code instead.
- **How the bot offsets were found:** the shipping exe keeps its log strings (e.g. "Creating %d AI Services."). Find the string, then the code that loads it (usually a small log helper), then that helper's caller. UFunction natives come from the native table: the function's name string, then a `{name, exec thunk}` pointer pair, then the thunk's call to the implementation.

## Find these first (in this order)

These decide whether a match runs at all. Everything else is polish.

1. **Replication: done (2026-12-21), not yet tested in game.** The client exe has no `UNetDriver::ServerReplicateActors`, and `UFortReplicationGraph` is gutted (its init slots are "ret" stubs; using it crashed in `GetMappingPolicy` on the first actor removal). So no ReplicationDriver is used: `NetDriver.cpp` hooks `Native::Engine::TickFlush` 0x1071A84 and runs the UE 5.1 legacy loop itself, with the natives and vtable indices in the "Replication" parts of `Offsets/Engine.h` (ReplicateActor 0x9B7BE94, SetChannelActor 0x10B72A4, CreateChannelByName 0xF61A34, FindActorChannelRef 0x9B88ED0, CallPreReplication 0x9A60474, IsNetStartupActor 0x10B812C; vtable IsNetRelevantFor 0x9B, Close 0x58, IsNetReady 0x62, ClientHasInitializedLevelFor 0x71, CMC SendClientAdjustment 0x2). Not done yet: dormancy, destruction info for destroyed map actors.
2. **Listening: done (2026-12-21).** `GetWorldContextFromWorld` 0xFD5938, `CreateNetDriver_Local` 0x15B91E4, `SetWorld` 0x15B7900, `InitListen` 0x6A7A754 (evidence in `Offsets/Engine.h`). The engine can't listen on its own in this exe because `UWorld::Listen` is compiled out of the client build, so these four are required. Also set: `SpawnActorClientContextJe` 0xFD9595. It NOPs the "due to client/server context" check in SpawnActor so the AI director and nav mesh can spawn. `AttemptDeriveFromURL` 0xFD5780 is hooked to return NM_DedicatedServer, and PatchAllNetModes removes the NetDriver shortcut in its callers.
3. **Launch patches.** The LaunchWindows byte patches and globals in `Engine.h` (RetPatch*, ReturnOnePatch*, JccPatch85, JmpPatchEB, MovAlOnePatch, PostOpenPatch84, launch globals, `GetGameCommandLine`/`Strncat` for `-RequiredPlayers=0`), plus `AttemptDeriveFromURL` / `WorldNetModePatch`. Without them the client may stay in lobby or not switch to server mode.
4. **Match flow.**
   - `Native::GameMode::HandleMatchHasStarted`, `FinishWorldInitialization`, `InitializeMapInfo`, `InitializeFlightPath` and `PlacePlayersInAircraft` (fallbacks exist but are simpler).
   - `OnPawnDeathNoRespawn` and `RemoveFromAlivePlayers`, needed for the alive count and eliminations.
   - `CopyGameMemberInfo` and `NotifyGameMemberAdded`, needed for squads.
5. **Bots (96 AI).** The spawn flow is now set for your exe (found 2026-12-21; each comment in `Offsets/FortniteAI.h` says how):
   - Set: `InitializeServices` 0xA217290, `CreateService` 0xA2171A0, `StartServiceManager` 0xA21E8A0, `StartPlayerBotsSpawningFlow` 0xA22BD08, `WaitForMatchAssignmentReady` 0xA22F144, `OnPawnAISpawned` 0xA0C09B8, `OnPossesedPawnDied` 0xA0C150C, `GetSquadLeader` 0xA0B8340, and vtable `StartService` = 86.
   - Still 0: the direct-queue fallback (`GetAISpawnerService`, `MakeSpawnerDataInstance`, `EnqueueSpawn`), which is only used if the native flow never starts. Also `GetCosmeticLoadout` (the spawner-component one; 0xA0B36A0 is the controller's, a different function), the inventory-owner vtable indices, `PlayerBots_StartSpawning`, `PlayerBots_OnAllBotsSpawned`, `PlayerBots_UnpauseWarmupFailSafe`, `PlayerBots_AssignBotTeam` and the `GameState_*Group*` team natives, `AircraftComponent_EnterAircraft` / `KickFromAircraft`, and `VFT PlayerBots_OnPlaylistLoaded`. Each has a fallback in the code.
   - Other confirmed layout: `UAthenaAIServicePlayerBots` vtable at 0xAB9CC10 (slot 86 Start, 87 OnStart, 89 StartPlayerBotsSpawningFlow). Flow step functions: StartEQSNavigationSampling 0xA22B7D0, WaitForNavigationReady 0xA22F310, WaitForEQSSamplingDone 0xA22ED00, CachePointsOnNavMesh 0xA215938.
6. **Death and respawn.** `Native::Player::OnPawnDied`, `ClientOnPawnDied`, `StartRespawnTimer*`, `SetServerTimeForRespawn`, `StartEndGamePhaseTeam`, plus `VFT::Player::PC_AcknowledgePossession`.
7. **Combat, damage and building.**
   - `Native::Pawn::OnDamageServer` and `VFT::Pawn::SetIsInsideSafeZone` / `UpdateOutsideSafeZone`, needed for storm damage.
   - `VFT::Pawn::SetDBNO` (a fallback exists).
   - `Native::Player::CantBuild` and `ReplaceBuildingActor`. Without them, building has no overlap check, and edits spawn and destroy pieces.
   - `Native::World::SMActorOnDamageServer` (an exec fallback exists).
8. **Items.** `Native::Player::GivePickupTo`, `FinishedTargetSpline` and `Construct/Destroy/AssignItemEntry` (C++ fallbacks exist). `Native::World::ContainerSpawnLoot` (a fallback exists).
9. **Abilities and emotes.**
   - `VFT::Plugins::AbilitySystemComponent_InternalServerTryActivateAbility` and `Native::Plugins::AbilitySystemComponent_InternalTryActivateAbility`.
   - `Native::Player/Pawn::ConstructAbilitySpec` and `GiveAbilityAndActivateOnce`.
   - `Member::Plugins::MinimalCueProxy_*`, needed for gameplay cue replication.
10. **Quests.** `Native::Quests::DoesObjectiveMatchStatEvent`, `QueueStatEvent`, `Construct/DestroyStatEvent`, `ProcessPendingStatEvents` and `HandleQuestUpdate`, plus the five MCP delegate/context natives. Quests only progress once these are set.

Lower priority: conversations (NPC dialogue choices), Living World / wildlife hooks, voice chat, replays, vehicle damage parts, nav cache baking, tournament stats.


## Offsets/Engine.h: 65 to find, 5 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::Engine::NetDriver_Flag811` | **TODO** | 32.11: UNetDriver+0x811 bool set to true right after CreateNetDriver_Local (FortGameModeAthena). 0 = skip |
| `Native::Engine::AddToTeam` | **TODO** | 32.11: 0x9B939E4  bool(AFortTeamInfo*, AController*) |
| `Native::Engine::AttemptDeriveFromURL` | `0x0FD5780` | ENetMode(const UWorld*) -> hooked to return 1 (NM_DedicatedServer); its callers' NetDriver checks are patched by PatchAllNetModes. 32.11: 0x2196B08 |
| `Native::Engine::BindTimerDelegate` | **TODO** | 32.11: 0x9A2EE20  void(FTimerDelegate*, UObject*, void(*)(UObject*)) |
| `Native::Engine::CheckCheckpointHeartBeat` | **TODO** | 32.11: 0x521AFC0  uint32() -> -1 |
| `Native::Engine::DestroyDelegate` | **TODO** | 32.11: 0x16E0B28  void(FDelegateBase*) |
| `Native::Engine::EnableVoiceChannelMutatorUsage` | **TODO** | 32.11: 0x12C5D6EC int32 global (CVar value) |
| `Native::Engine::EvaluateVoiceChannelMutators` | **TODO** | 32.11: 0x917F200  bool(AFortGameModeAthena*, FString* OutChannel, AFortPlayerControllerZone*) |
| `Native::Engine::FindTimer` | **TODO** | 32.11: 0x16CF6F4  FTimerData*(FTimerManager*, FTimerHandle*) |
| `Native::Engine::FJsonSerializer_Deserialize` | **TODO** | 32.11: 0x22CB314  bool(TJsonReader*, TSharedPtr<FJsonObject>*, int32 Flags) |
| `Native::Engine::FortEngineFloatGlobal` | **TODO** | 32.11: 0x130DCC64 float global, set to 0 |
| `Native::Engine::GetGameCommandLine` | **TODO** | 32.11: 0x1AE85B0  wchar_t*()  (FCommandLine::Get buffer) |
| `Native::Engine::GetIdentityInterface` | **TODO** | 32.11: 0x2C7C0F0  TSharedRef*(IOnlineSubsystem*, TSharedRef*) |
| `Native::Engine::GetMaxTickRate` | **TODO** | 32.11: 0x189FE98  float(UEngine*, float DeltaTime, bool bAllowFrameRateSmoothing) -> 30 |
| `Native::Engine::GetMcpGameService` | **TODO** | 32.11: 0x1F60394  TSharedRef*(IOnlineSubsystem*, TSharedRef*) |
| `Native::Engine::GetNewAreaID` | **TODO** | 32.11: 0x76ED438  int32(ARecastNavMesh*, const UClass* AreaClass) |
| `Native::Engine::GetServerWorldTimeSeconds` | **TODO** | 32.11: 0x1E35794  double(AGameStateBase*) (23.10 SDK: float). GetTimeSeconds 0x19C3A38 replaced by UGameplayStatics::GetTimeSeconds |
| `Native::Engine::GetWorldTimerManager` | **TODO** | 32.11: 0x16D2DC0  FTimerManager*(AActor*) |
| `Native::Engine::InternalClearTimer` | **TODO** | 32.11: 0x177914C  void(FTimerManager*, FTimerHandle) |
| `Native::Engine::InternalSetTimer` | **TODO** | 32.11: 0x16D1304  void(FTimerManager*, FTimerHandle*, FTimerUnifiedDelegate&&, float Rate, const FTimerManagerTimerParameters*) |
| `Native::Engine::IOnlineSubsystem_Get` | **TODO** | 32.11: 0x21048AC  IOnlineSubsystem*(const FName&) |
| `Native::Engine::JccPatch85` | **TODO** | 32.11: 0x1E349CB  uint8 0x85 (je -> jne) |
| `Native::Engine::JmpPatchEB` | **TODO** | 32.11: 0x3425033  uint8 0xEB (jcc -> jmp) |
| `Native::Engine::LaunchGlobalBool` | **TODO** | 32.11: 0x12DDB468 bool global, set to false before the Initters |
| `Native::Engine::LaunchGlobalInt32` | **TODO** | 32.11: 0x12C4E6D0 int32 global, set to 2 before the Initters |
| `Native::Engine::LaunchGlobalUInt32` | **TODO** | 32.11: 0x12F2F6F0 uint32 global, set to 1 before the Initters |
| `Native::Engine::MakeUnifiedTimerDelegate` | **TODO** | 32.11: 0x16D118C  FTimerUnifiedDelegate*(FTimerUnifiedDelegate*, FTimerDelegate*) |
| `Native::Engine::McpProcessRequest` | **TODO** | 32.11: 0x762A4A0  void(IOnlineSubsystem*, McpGameService*, const FUniqueNetId*, const TSharedRef<IHttpRequest>*) |
| `Native::Engine::McpSubsystemName` | **TODO** | 32.11: 0x12ED97E8 FName global ("MCP") |
| `Native::Engine::MovAlOnePatch` | **TODO** | 32.11: 0x1B555CB  uint16 0x01B0 (mov al,1) + uint32 0x90909090 at +2 |
| `Native::Engine::PostInitGlobalBoolFalse` | **TODO** | 32.11: 0x12D4E1CA bool global, set to false after the Initters |
| `Native::Engine::PostInitGlobalBoolTrue` | **TODO** | 32.11: 0x12D4E166 bool global, set to true after the Initters |
| `Native::Engine::PostOpenPatch84` | **TODO** | 32.11: 0x727C6C7  uint8 0x84, applied after the map open |
| `Native::Engine::RetPatch1` | **TODO** | 32.11: 0xA0E8124  uint8 0xC3 (ret) |
| `Native::Engine::RetPatch2` | **TODO** | 32.11: 0x403B258  uint8 0xC3 |
| `Native::Engine::RetPatch3` | **TODO** | 32.11: 0x4336B38  uint8 0xC3 |
| `Native::Engine::RetPatch4` | **TODO** | 32.11: 0x4336BAC  uint8 0xC3 |
| `Native::Engine::RetPatch5` | **TODO** | 32.11: 0xC6A3B28  uint8 0xC3 |
| `Native::Engine::RetPatch6` | **TODO** | 32.11: 0xA0A47F0  uint8 0xC3 |
| `Native::Engine::ReturnOnePatch1` | `0x8984E54` | 23.10: player reservation validator ("No reservation in game." kick). 32.11: 0x9EFA710  uint32 0xC0FFC031 + uint8 0xC3 at +4 (xor eax,eax; inc eax; ret) |
| `Native::Engine::ReturnOnePatch2` | **TODO** | 32.11: 0x9F10000  same |
| `Native::Engine::ReturnOnePatch3` | **TODO** | 32.11: 0x9210FC8  same |
| `Native::Engine::SendClientAdjustment` | not needed | 32.11: 0x71152EC  void(APlayerController*). 23.10 calls the movement component's INetworkPredictionInterface slot 2 instead (`VFT::Engine::NetworkPrediction_SendClientAdjustment`) |
| `Native::Engine::SendRequestNow` | `0x1BBF8B0` | 23.10: Context 1 = dedicated_server route ("without WITH_SERVER_CODE" error), so it is forced to 3. 32.11: 0x7DE4ED0  void*(UMcpProfileGroup*, FMcpRequest*, int32 Context) |
| `Native::Engine::SendVoiceChatToken` | **TODO** | 32.11: 0x9A45C00  void(AFortGameModeZone*, AFortPlayerControllerZone*, int32 RequestID, bool, const FString& ChannelName) |
| `Native::Engine::Strncat` | **TODO** | 32.11: 0x29866B8  wchar_t*(wchar_t* Dest, const wchar_t* Src, int32 MaxLen) |
| `Native::Engine::TickFlush` | `0x1071A84` | void(UNetDriver*, float DeltaSeconds): UIpNetDriver vtable 0xA938E78 slot 0x69, called by InternalTickFlush 0x1079944. Runs the Tickers and the replication loop. 32.11: 0x23CE5C4 |
| `Native::Engine::TJsonReaderFactory_Create` | **TODO** | 32.11: 0x27DF56C  TSharedRef*(TSharedRef*, const FString*) |
| `Native::Engine::TryGetStringField` | **TODO** | 32.11: 0x22C9958  bool(FJsonObject*, const FJsonKey*, FString*) |
| `Native::Engine::TSharedRef_Destructor` | **TODO** | 32.11: 0x14EAAD8  void(FSharedRef*) |
| `Native::Engine::UniqueNetIdRepl_ToString` | **TODO** | 32.11: 0x35E21FC  FString*(const FUniqueNetIdRepl*, FString*). Fallback: UFortKismetLibrary::GetDebugStringForUniqueId |
| `Native::Engine::UrlDefaultPort` | **TODO** | 23.10 only: FURL::UrlConfig.DefaultPort (int32), written when Config Port != 7777 and the engine listens itself |
| `Native::Engine::WorldNetModePatch` | **TODO** | 32.11: 0x338C8F8  uint8 1 |
| `VFT::Engine::GameModeZone_SendVoiceChatChannelJoin` | **TODO** | 32.11: 0x1B8  void(AFortGameModeZone*, AFortPlayerControllerZone*) |
| `VFT::Engine::HttpRequest_GetResponse` | **TODO** | 32.11: 0x24   TSharedPtr<IHttpResponse>*(IHttpRequest*, TSharedPtr*) |
| `VFT::Engine::HttpRequest_GetStatus` | **TODO** | 32.11: 0x2    EHttpRequestStatus(IHttpRequest*) |
| `VFT::Engine::HttpRequest_SetContentAsString` | **TODO** | 32.11: 0x12   void(IHttpRequest*, const FString&) |
| `VFT::Engine::HttpRequest_SetHeader` | **TODO** | 32.11: 0x16   void(IHttpRequest*, const FString&, const FString&) |
| `VFT::Engine::HttpRequest_SetURL` | **TODO** | 32.11: 0xD    void(IHttpRequest*, const FString&) |
| `VFT::Engine::HttpRequest_SetVerb` | **TODO** | 32.11: 0xC    void(IHttpRequest*, const FString&) |
| `VFT::Engine::HttpResponse_GetContentAsString` | **TODO** | 32.11: 0xC    FString*(IHttpResponse*, FString*) |
| `VFT::Engine::IdentityInterface_GetUniquePlayerId` | **TODO** | 32.11: 0x22   TSharedPtr<const FUniqueNetId>*(IOnlineIdentity*, TSharedPtr*, int32 LocalUserNum) |
| `VFT::Engine::McpGameService_CreateRequest` | **TODO** | 32.11: 0x1B   TSharedRef<IHttpRequest>*(Service*, TSharedRef*) |
| `VFT::Engine::McpGameService_GetBaseUrl` | **TODO** | 32.11: 0xB    FString*(Service*, FString*) |
| `VFT::Engine::ServerReplicateActors` | removed | No ReplicationDriver is used on 23.10: UReplicationGraph::ServerReplicateActors 0x6F45D1C only bumps ReplicationFrame. NetDriver.cpp replicates instead |
| `Native::Engine::CreateNetDriver_Local` | `0x15B91E4` | UNetDriver*(UEngine*, FWorldContext&, FName NetDriverDefinition, FName NetDriverName): logs "CreateNamedNetDriver failed to create driver from definition %s"; called by CreateNamedNetDriver_Local 0x15B9188. 32.11: 0x2EF3758 |
| `Native::Engine::GetWorldContextFromWorld` | `0x0FD5938` | FWorldContext*(UEngine*, UWorld*): walks Engine+0xD50 WorldList, matches Context+0x2B8. Called by UEngine::CreateNamedNetDriver 0x15B9138. 32.11: 0x1973A84 |
| `Native::Engine::InitListen` | `0x6A7A754` | bool(UIpNetDriver*, FNetworkNotify*, FURL&, bool bReuseAddressAndPort, FString& Error): vtable slot 90, calls InitBase (slot 88) then logs "%s IpNetDriver listening on port %i". 32.11: 0x734AB88 |
| `Native::Engine::SetWorld` | `0x15B7900` | void(UNetDriver*, UWorld*): UIpNetDriver vtable 0xA938E78 slot 123; writes World +0x150, WorldPackage +0x158, Notify +0x228 (= World+0x28). 32.11: 0x29664C8 |
| `Native::Engine::SpawnActorClientContextJe` | `0x0FD9595` |  |

## Offsets/FortniteAI.h: 99 to find, 22 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::FortniteAI::AircraftComponent_bJumped` | **TODO** | 32.11: 0x140 bool |
| `Member::FortniteAI::AthenaNavSystem_PlaylistLoadPending` | **TODO** | 32.11: 0x18C8 |
| `Member::FortniteAI::BotController_PendingRespawn` | **TODO** | 32.11: 0xC68 non-null while a respawn is pending |
| `Member::FortniteAI::GameState_GroupMemberAddedEvent` | **TODO** | 32.11: 0x1C60 |
| `Member::FortniteAI::GameState_SquadGroups` | **TODO** | 32.11: 0x1A68 |
| `Member::FortniteAI::GameState_TeamGroups` | **TODO** | 32.11: 0x1A30 |
| `Member::FortniteAI::MMRSpawningInfo_BracketHigh` | **TODO** | 32.11: 0xC   int32 |
| `Member::FortniteAI::MMRSpawningInfo_BracketLow` | **TODO** | 32.11: 0x8   int32 in FMMRSpawningPlayerBotsRuntimeInfo |
| `Member::FortniteAI::MMRSpawningInfo_TotalAmountToSpawn` | **TODO** | 32.11: 0x34  int32 |
| `Member::FortniteAI::MMRSpawningInfo_TotalWeight` | **TODO** | 32.11: 0x30  int32 |
| `Member::FortniteAI::NavDataChunk_NavigationDataName` | **TODO** | 32.11: 0x28 FName |
| `Member::FortniteAI::NavigationData_Generator` | **TODO** | 32.11: 0x368 FNavDataGenerator* |
| `Member::FortniteAI::NavigationSystem_CustomLinks` | **TODO** | 32.11: 0x470 TSet of custom link ids |
| `Member::FortniteAI::NavigationSystem_InitialLockFlags` | **TODO** | 32.11: 0x3C8 bit 0 = initial lock active |
| `Member::FortniteAI::PickUpLoot_InteractionStatusKeyId` | **TODO** | 32.11: 0x88  uint16 blackboard key id |
| `Member::FortniteAI::PlayerBots_SelectedMMRRow` | **TODO** | 32.11: 0xE00 FMMRSpawningBracketBotDataTableRow* |
| `Member::FortniteAI::PlayerBots_WarmupFailSafeTimer` | **TODO** | 32.11: 0xE40 FTimerHandle |
| `Member::FortniteAI::RecastNavMesh_GenerationParams` | **TODO** | 32.11: 0x514 (0x54 bytes) |
| `Member::FortniteAI::RecastNavMesh_Impl` | **TODO** | 32.11: 0x750 FPImplRecastNavMesh* |
| `Member::FortniteAI::RecastNavMesh_TileParams` | **TODO** | 32.11: 0x570 (0x28 bytes) |
| `Member::FortniteAI::RecastNavMeshDataChunk_NumTiles` | **TODO** | 32.11: 0x38 int32 |
| `Native::FortniteAI::AircraftComponent_EnterAircraft` | **TODO** | 32.11: 0x965F1E0  void(UFortControllerComponent_Aircraft*, AFortAthenaAircraft*) |
| `Native::FortniteAI::AircraftComponent_KickFromAircraft` | **TODO** | 32.11: 0x9667574  void(UFortControllerComponent_Aircraft*) |
| `Native::FortniteAI::AthenaLoadout_Assign` | **TODO** | 32.11: 0x25D58A0  FFortAthenaLoadout*(FFortAthenaLoadout*, const FFortAthenaLoadout*) |
| `Native::FortniteAI::AthenaNavSystem_OnInitialPlaylistLoad` | **TODO** | 32.11: 0xA7F6094  void(UNavigationSystemV1*) |
| `Native::FortniteAI::AthenaNavSystem_RemoveNavigationLocks` | **TODO** | 32.11: 0xA8049B4  void(UAthenaNavSystem*) |
| `Native::FortniteAI::Blackboard_RegisterObserver` | **TODO** | 32.11: 0x773699C  void*(UBlackboardComponent*, uint64* Handle, uint16 KeyId, UObject*, void* Delegate) |
| `Native::FortniteAI::BotController_ApplyCosmeticLoadout` | **TODO** | 32.11: 0xA7713DC  void(Controller, void* CosmeticLoadout) |
| `Native::FortniteAI::BotController_DropInventoryItems` | **TODO** | 32.11: 0xA778D28  void(Controller, AFortPawn*) |
| `Native::FortniteAI::BotController_DropLootOnDeath` | **TODO** | 32.11: 0xA778F28  void(Controller, AFortPawn*) |
| `Native::FortniteAI::BotController_FinishPendingRespawn` | **TODO** | 32.11: 0xA795818  void(AFortAthenaAIBotController*) |
| `Native::FortniteAI::BotController_HandlePickupPostSpawnOnDeath` | **TODO** | 32.11: 0xA785A00  void(AActor*, AFortPickup*, int32) |
| `Native::FortniteAI::BotController_OnPawnDied` | **TODO** | 32.11: 0xA78E59C  void(Controller, AFortPawn*, float, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AActor*) |
| `Native::FortniteAI::BotController_RespawnPlayerAfterDeath` | **TODO** | 32.11: 0xA794F88  void(Controller, const FVector*, const FRotator*, float, bool) |
| `Native::FortniteAI::BotController_RestartBot` | **TODO** | 32.11: 0xA795F38  bool(Controller, AActor* StartSpot, const FVector*) |
| `Native::FortniteAI::EnqueueSpawn` | **TODO** | Phoebe 0x9C219B0 is NOT a function start in CL-23443094 (other build). (SpawnerService, DataInstance, FTransform*, Delegate*, int32, char) |
| `Native::FortniteAI::FetchPlayerBotNameAndID_PatchSite` | **TODO** | 32.11: 0xA771812  15-byte patch inside the bot name setup, rel32 call at +9 |
| `Native::FortniteAI::FindWeaponTypeForStats` | **TODO** | Phoebe 0x0F330E8 is NOT a function start in CL-23443094 (other build). (const UFortItemDefinition*) -> uint8 |
| `Native::FortniteAI::FortniteMainVersionGuid` | **TODO** | 32.11: 0xF230510  global FGuid (16 bytes) |
| `Native::FortniteAI::GameState_AddToPlayerGroup` | **TODO** | 32.11: 0x27E144C  void(void* Group, APlayerState*) |
| `Native::FortniteAI::GameState_BroadcastGroupMemberAdded` | **TODO** | 32.11: 0x33C14A0  void(void* Event, uint8 SquadId, uint8 TeamIndex, APlayerState*) |
| `Native::FortniteAI::GameState_FindOrAddPlayerGroup` | **TODO** | 32.11: 0x27E13F8  void*(void* GroupMap, uint32 Id) |
| `Native::FortniteAI::GetAISpawnerService` | **TODO** | Phoebe 0x9C1FF84 is NOT a function start in CL-23443094 (other build). GetAISpawnerService(World) |
| `Native::FortniteAI::GetCosmeticLoadout` | **TODO** | Phoebe 0x9BC5E18 is NOT a function start in CL-23443094 (other build). FortAthenaAISpawnerDataComponent_CosmeticLoadout GetLoadout |
| `Native::FortniteAI::GetInventoryOwnerInterfaceClass` | **TODO** | Phoebe 0x22CA054 is NOT a function start in CL-23443094 (other build). UFortInventoryOwnerInterface::StaticClass |
| `Native::FortniteAI::InteractionType_Construct` | **TODO** | 32.11: 0x9A90180  FInteractionType*(FInteractionType*, AFortPlayerPawn*, ETInteractionType) |
| `Native::FortniteAI::Item_ShouldAlwaysDropOnDeathOrLogout` | **TODO** | 32.11: 0x9206ADC  bool(UFortWorldItem*, bool) |
| `Native::FortniteAI::Item_ShouldDropOrDestroyByItemType` | **TODO** | 32.11: 0x9206B68  void(AController*, UFortWorldItemDefinition*, bool*, bool*) |
| `Native::FortniteAI::ItemDefinition_GetPickupComponentData` | **TODO** | 32.11: 0x1BC59A8  FFortItemComponentData_Pickup*(UFortWorldItemDefinition*) |
| `Native::FortniteAI::ItemDefinition_HasItemTrait` | **TODO** | 32.11: 0x1BC5A54  bool(UObject*, const FGameplayTag*) |
| `Native::FortniteAI::MakeSpawnerDataInstance` | **TODO** | Phoebe 0x9BBB088 is NOT a function start in CL-23443094 (other build). (SpawnerDataClass, Outer) |
| `Native::FortniteAI::Matchmaking_bHasMMR` | **TODO** | 32.11: 0x130DCA9A  bool |
| `Native::FortniteAI::Matchmaking_MMR` | **TODO** | 32.11: 0x12C5D8A4  int32 |
| `Native::FortniteAI::MMRSpawningInfo_DestructItems` | **TODO** | 32.11: 0xA8BF504  void(FMMRSpawningInfo*, int32) |
| `Native::FortniteAI::Pickup_FlyToPlayer` | **TODO** | 32.11: 0x9CD3254  void(AFortPickup*, AFortPlayerPawn*) |
| `Native::FortniteAI::PickUpLoot_CreateObserverDelegate` | **TODO** | 32.11: 0xA988A14  void*(void* Out, Service, void* Method, UBehaviorTreeComponent**) |
| `Native::FortniteAI::PlayerBots_AssignBotTeam` | **TODO** | 32.11: 0xA8C41F8  void(UAthenaAIServicePlayerBots*, AFortAthenaAIBotController*, AFortTeamInfo*, uint8) |
| `Native::FortniteAI::PlayerBots_ComputePOISquadRepartition` | **TODO** | 32.11: 0xA8C8C44  void(UAthenaAIServicePlayerBots*) |
| `Native::FortniteAI::PlayerBots_ForcedSpawnAmount` | **TODO** | 32.11: 0x12C62824  float cvar |
| `Native::FortniteAI::PlayerBots_IsBotEnabled` | **TODO** | 32.11: 0xA8D2534  bool(UWorld*, bool) |
| `Native::FortniteAI::PlayerBots_MaxSpawnAmount` | **TODO** | 32.11: 0x12C6281C  int32 cvar |
| `Native::FortniteAI::PlayerBots_OnAllBotsSpawned` | **TODO** | 32.11: 0xA8D5C90  void(UAthenaAIServicePlayerBots*) |
| `Native::FortniteAI::PlayerBots_StartSpawning` | **TODO** | 32.11: 0xA8E2FDC  void(UAthenaAIServicePlayerBots*, void* FlowNode) |
| `Native::FortniteAI::PlayerBots_UnpauseWarmupFailSafe` | **TODO** | 32.11: 0xA8E47EC  void(UAthenaAIServicePlayerBots*) |
| `Native::FortniteAI::PlayerBotsSpawnStep` | **TODO** | Phoebe 0x9C176E0 is NOT a function start in CL-23443094 (other build). native spawn step (reads CachedMMRSpawningInfo), reference only |
| `Native::FortniteAI::PlayerState_ApplyCharacterCustomization` | **TODO** | 32.11: 0xA2C731C  void(APlayerState*, AFortPawn*, bool) |
| `Native::FortniteAI::QosInterface_Get` | **TODO** | 32.11: 0x2C7E224  void**(void** OutSharedRef) |
| `Native::FortniteAI::QosInterface_GetRegionId` | **TODO** | 32.11: 0x2C7E040  FString*(void* Qos, FString* Out) |
| `Native::FortniteAI::QosInterface_Release` | **TODO** | 32.11: 0x14EAAD8  void(void** SharedRef) |
| `Native::FortniteAI::RecastNavMesh_MarkEmptyTileCacheLayers` | **TODO** | 32.11: 0x76F1BC8  void(ARecastNavMesh*, int32 X, int32 Y) |
| `Native::FortniteAI::RecastNavMesh_OnNavAreaEvent` | **TODO** | 32.11: 0x76CEB84  void(ARecastNavMesh*, const UClass*, int32 Event) |
| `Native::FortniteAI::RecastNavMeshDataChunk_AttachTiles` | **TODO** | 32.11: 0x7703F98  TArray<uint64>*(Chunk, TArray<uint64>*, ARecastNavMesh*, bool, bool) |
| `Native::FortniteAI::RecastNavMeshDataChunk_Serialize` | **TODO** | 32.11: 0x771ACA0  void(URecastNavMeshDataChunk*, FArchive*, int32 Version) |
| `Native::FortniteAI::ServiceLoot_RegisterChestLootInOctree` | **TODO** | 32.11: 0xA8DCEA4  void(UAthenaAIServiceLoot*, ABuildingContainer*, uint8 bSearched) |
| `Native::FortniteAI::ServiceLoot_RegisterPickupLootInOctree` | **TODO** | 32.11: 0xA8DD2D0  void(UAthenaAIServiceLoot*, AFortPickup*) |
| `VFT::FortniteAI::AIBotConversation_ApplyToPawn` | **TODO** | 32.11: 0x5B  uint64(Component, APawn*) |
| `VFT::FortniteAI::Archive_GetCustomVersions` | **TODO** | 32.11: 0xB   FArchive::GetCustomVersions |
| `VFT::FortniteAI::Archive_Serialize` | **TODO** | 32.11: 0x2E  FArchive::Serialize(void*, int64) |
| `VFT::FortniteAI::BotSkillSet_GetDigestedClass` | **TODO** | 32.11: 0x59  UClass**(UObject* SkillSet, UClass** Out) |
| `VFT::FortniteAI::CosmeticLibrary_GetDances` | **TODO** | 32.11: 0x5F  void(Component, TArray<UAthenaDanceItemDefinition*>*, AFortAthenaAIBotController*) |
| `VFT::FortniteAI::CosmeticLibrary_OnSpawned` | **TODO** | 32.11: 0x5B  void(Component, APawn*) |
| `VFT::FortniteAI::InteractInterface_ServerInteract` | **TODO** | 32.11: 0x15  bool(void* Interface, FInteractionType*) |
| `VFT::FortniteAI::InventoryBase_GetInventoryItems` | **TODO** | Phoebe index 0x5A is from another build, unverified for CL-23443094. FortAthenaAISpawnerDataComponent_InventoryBase |
| `VFT::FortniteAI::InventoryOwner_CreateInventory` | **TODO** | Phoebe index 3 is from another build, unverified for CL-23443094. IFortInventoryOwnerInterface |
| `VFT::FortniteAI::InventoryOwner_InitializeInventory` | **TODO** | Phoebe index 4 is from another build, unverified for CL-23443094. |
| `VFT::FortniteAI::InventoryOwner_RemoveInventoryItem` | **TODO** | 32.11: 0x3D  bool(void* Interface, FGuid&, int32, bool, bool) |
| `VFT::FortniteAI::NavDataGenerator_CancelBuild` | **TODO** | 32.11: 0x3   void(FNavDataGenerator*) |
| `VFT::FortniteAI::NavDataGenerator_RebuildAll` | **TODO** | 32.11: 0x1   void(FNavDataGenerator*) |
| `VFT::FortniteAI::NavigationSystem_SpawnMissingNavData` | **TODO** | 32.11: 0x92  void(UNavigationSystemV1*) |
| `VFT::FortniteAI::PatrolPath_BeginPlay` | **TODO** | 32.11: 0x74  void(AFortAthenaPatrolPath*) |
| `VFT::FortniteAI::PickUpLoot_OnBecomeRelevant` | **TODO** | 32.11: 0x63  void(Service, UBehaviorTreeComponent*, uint8*) |
| `VFT::FortniteAI::PlayerBots_GetPlaylistMaxPlayerCount` | **TODO** | 32.11: 0x64  int32(UAthenaAIServicePlayerBots*) |
| `VFT::FortniteAI::PlayerBots_OnPlaylistLoaded` | **TODO** | 32.11: 0x59  void(UAthenaAIServicePlayerBots*) |
| `VFT::FortniteAI::PlayerPawnAthena_PrepareWarmupUnspawn` | **TODO** | 32.11: 0x271  void(AFortPlayerPawnAthena*, bool) |
| `VFT::FortniteAI::RecastNavMesh_BuildChunk` | **TODO** | 32.11: 0xEC  void(ARecastNavMesh*, FBox*, ANavigationDataChunkActor*, FBox*) |
| `VFT::FortniteAI::RecastNavMesh_OnTilesAttached` | **TODO** | 32.11: 0x119 void(ARecastNavMesh*, TArray<uint64>*) |
| `VFT::FortniteAI::RuntimeParameters_ApplySkillSet` | **TODO** | 32.11: 0x59  void(UObject* Params, int32 SkillLevel, UObject* SkillSet) |
| `VFT::FortniteAI::RuntimeParametersProvider_Fill` | **TODO** | 32.11: 0x3   int32(void* Provider, UObject*, int32 SkillLevel, int32) |
| `VFT::FortniteAI::RuntimeParametersProvider_GetClasses` | **TODO** | 32.11: 0x2   void(void* Provider, TArray<UClass*>*) |
| `Member::FortniteAI::AIService_Flags` | `0x70` | bit 0 = started |
| `Member::FortniteAI::AIServiceManager_AIServices` | `0x50` |  |
| `Member::FortniteAI::AISystem_AIServiceManager` | `0x1E0` | UFortAISystem::AIServiceManager |
| `Member::FortniteAI::BotInventoryInfo_ItemType` | `0x10` | FFortBotInventoryInfo native tail |
| `Member::FortniteAI::BotInventoryInfo_WeaponType` | `0x11` |  |
| `Member::FortniteAI::MMRSpawningInfo_AISpawnerData` | `0x10` |  |
| `Member::FortniteAI::MMRSpawningInfo_ElementSize` | `0x28` | +0x00 Skill, +0x04 Weight, +0x08 NumBots, +0x10 AISpawnerData |
| `Member::FortniteAI::MMRSpawningInfo_NumBots` | `0x8` |  |
| `Member::FortniteAI::MMRSpawningInfo_SpawningInfos` | `0x20` | TArray<FMMRSpawningInfo> inside CachedMMRSpawningInfo |
| `Member::FortniteAI::MMRSpawningInfo_Weight` | `0x4` |  |
| `Member::FortniteAI::PlayerBots_ConnectedPlayers` | `0xC70` |  |
| `Member::FortniteAI::PlayerBots_SpawningFlow` | `0xB40` | flow handle, non-null once the flow started |
| `Member::FortniteAI::World_AISystem` | `0x150` | UWorld::AISystem (the 23.10 SDK says 0x160; SDK field is tried first) |
| `Native::FortniteAI::CreateService` | `0xA2171A0` | Found in CL-23443094: logs "Creating AI Service of class %s". (Phoebe had 0x9BFFAB4.) UAthenaAIServiceManager::CreateService(Manager, Class) |
| `Native::FortniteAI::GetSquadLeader` | `0xA0B8340` | Found in CL-23443094: logs "No AFortPlayerStateAthena / No FortGameStateAthena in AFortAthenaAIBotController::GetSquadLeader()". (Phoebe had 0x9A9B96C.) AFortAthenaAIBotController::GetSquadLeader(Controller) -> AController* |
| `Native::FortniteAI::InitializeServices` | `0xA217290` | Found in CL-23443094: logs "Creating %d AI Services", calls CreateService per class, appends to Manager+0x50. (Phoebe had 0x9BFFC74.) UAthenaAIServiceManager::InitializeServices(Manager, TArray<UClass*>*, Outer) |
| `Native::FortniteAI::OnPawnAISpawned` | `0xA0C09B8` | Found in CL-23443094: logs "AFortAthenaAIBotController::OnPawnAISpawned"; rcx is the controller interface at +0x3C0, rdx the AFortAIPawn. (Phoebe had 0x9AA3F74.) AFortAthenaAIBotController::OnPawnAISpawned |
| `Native::FortniteAI::OnPossesedPawnDied` | `0xA0C150C` | Found in CL-23443094: called by execOnPossesedPawnDied (0xA0D9718, from the native table); logs "OnPossesedPawnDied(): [%s] killed by". (Phoebe had 0x9AA4AC4.) AFortAthenaAIBotController::OnPossesedPawnDied |
| `Native::FortniteAI::StartPlayerBotsSpawningFlow` | `0xA22BD08` | Found in CL-23443094: PlayerBots vtable slot 89; builds the ":PlayerBotsSpawningFlow" flow and stores it at Service+0xB40. (Phoebe had 0x9C17338.) UAthenaAIServicePlayerBots::StartPlayerBotsSpawningFlow |
| `Native::FortniteAI::StartServiceManager` | `0xA21E8A0` | Found in CL-23443094: UAthenaAIServiceManager::InitializeServices(): logs "Initializing %d AI Services", calls service vtable slot 86 (Start) on each; the game calls it right after InitializeServices. Only uses rcx. (Phoebe had 0x9C09748.) UAthenaAIServiceManager::Start(Manager, nullptr, nullptr) |
| `Native::FortniteAI::WaitForMatchAssignmentReady` | `0xA22F144` | Found in CL-23443094: flow step named "WaitForMatchAssignmentReady"; writes Service+0xC70. Real signature is (Service, FlowHandle*). (Phoebe had 0x9C1A6DC.) PlayerBots flow step |
| `VFT::FortniteAI::StartService` | `86` | Verified in CL-23443094: UAthenaAIServicePlayerBots vtable 0xAB9CC10 slot 86 (0xA2216E8) ends in UAthenaAIService start 0xA22B498 ("AI Service '%s' started.", sets Flags bit 0, calls OnStart slot 87). UAthenaAIService::Start (service vtable) |

## Offsets/GameMode.h: 43 to find, 2 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::GameMode::GameMode_bAllowJoinInProgress` | **TODO** | 32.11: 0x1018 bool, cleared in StartAircraftPhase when the playlist allows join in progress |
| `Member::GameMode::MapDiscoverability_bDisabled` | **TODO** | 32.11: 0x39C  bool on UFortControllerComponent_MapDiscoverability |
| `Member::GameMode::NearbyPerception_CachedAIDirector` | **TODO** | 32.11: 0xB8   TWeakObjectPtr<AFortAIDirector> on UFortNearbyActorsPerceptionComponent |
| `Native::GameMode::AddActorToReplicationList` | **TODO** | 32.11: 0x9B926EC  int32(AFortSpecialActorReplicationInfo*, FSpecialActorData*) |
| `Native::GameMode::BroadcastGamePhaseStepUpdatedEvent` | **TODO** | 32.11: 0x29D2A04  void(const UClass*, UObject* GameState, EAthenaGamePhaseStep*, UObject* Sender) |
| `Native::GameMode::CanVisitPoi` | **TODO** | 32.11: 0x9273890  bool(AFortPlayerControllerGameplay*) |
| `Native::GameMode::ConstructSpecialActorData` | **TODO** | 32.11: 0x9B8FEF0  FSpecialActorData*(FSpecialActorData*) |
| `Native::GameMode::CopyGameMemberInfo` | **TODO** | 32.11: 0x34B112C  FGameMemberInfo*(FGameMemberInfo* Dest, const FGameMemberInfo* Src) |
| `Native::GameMode::CopyGameplayTagContainer` | **TODO** | 32.11: 0x1895304  FGameplayTagContainer*(FGameplayTagContainer* Dest, const FGameplayTagContainer* Src) |
| `Native::GameMode::CopySlateBrush` | **TODO** | 32.11: 0x19794CC  FSlateBrush*(FSlateBrush* Dest, const FSlateBrush* Src) |
| `Native::GameMode::DestroyItemEntry` | **TODO** | 32.11: 0x1BC5354  void(FFortItemEntry*)  ~FFortItemEntry |
| `Native::GameMode::DestroySpecialActorData` | **TODO** | 32.11: 0x90BC848  void(FSpecialActorData*) |
| `Native::GameMode::FinishWorldInitialization` | **TODO** | 32.11: 0x918177C  void(AFortGameModeAthena*, AActor* WorldManager) |
| `Native::GameMode::GetPlayerBotsService` | **TODO** | 32.11: 0x8F35808  UAthenaAIServicePlayerBots*(UWorld*) |
| `Native::GameMode::GetSupplyDropSpawnData` | **TODO** | 32.11: 0x3E88E08  void(AFortAthenaSupplyDrop*, float& MinSpawnHeight, float& MaxSpawnHeight) |
| `Native::GameMode::HandleMatchHasStarted` | **TODO** | 32.11: 0x9184E1C  void(AFortGameModeAthena*) |
| `Native::GameMode::HandlePawnKilled` | **TODO** | 32.11: 0x9186CF8  void(AGameModeBase*, AActor* Killer, AController*, AFortPawn*, FGameplayTagContainer*) |
| `Native::GameMode::HandleStartingNewPlayerPatch` | **TODO** | 32.11: 0x1BED710  uint16 0x9090 |
| `Native::GameMode::InitializeFlightPath` | **TODO** | 32.11: 0x9101F80  void(AFortAthenaMapInfo*, AFortGameStateAthena*, UFortGameStateComponent_BattleRoyaleGamePhaseLogic* (23.10: AFortGameModeAthena*), bool, double, float, float) |
| `Native::GameMode::InitializeMapInfo` | **TODO** | 32.11: 0x918DD7C  AFortAthenaMapInfo*(AFortGameModeAthena*, AFortGameStateAthena*) |
| `Native::GameMode::InitializePoiManager` | **TODO** | 32.11: 0x927B760  void(AFortPoiManager*) |
| `Native::GameMode::InitNopPatch` | **TODO** | 32.11: 0x21CB85D  6x 0x90 |
| `Native::GameMode::NotifyGameMemberAdded` | **TODO** | 32.11: 0x27E12C0  void(AFortGameStateAthena*, uint8 SquadId, uint8 TeamIndex, FUniqueNetIdRepl*) |
| `Native::GameMode::OnPawnDeathNoRespawn` | **TODO** | 32.11: 0x91886F8  void(AFortGameModeAthena*, AFortPlayerPawnAthena*) |
| `Native::GameMode::PlacePlayersInAircraft` | **TODO** | 32.11: 0x348143C  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*)  (23.10: AFortGameModeAthena*) |
| `Native::GameMode::ProcessTagDeltaForController` | **TODO** | 32.11: 0x927FBB4  void(AFortPoiManager*, AFortPlayerControllerGameplay*, TArray<FGameplayTag>& Exited, TArray<FGameplayTag>& Entered) |
| `Native::GameMode::ReadyToStartMatchPatch` | **TODO** | 32.11: 0x1AC2464  uint16 0x9090 (jump NOP) |
| `Native::GameMode::RemoveActorFromReplicationList` | **TODO** | 32.11: 0x9BA8168  void(AFortSpecialActorReplicationInfo*, FName SpecialActorID) |
| `Native::GameMode::RemoveFromAlivePlayers` | **TODO** | 32.11: 0x918B8D4  void(AFortGameModeAthena*, AFortPlayerControllerAthena*, AFortPlayerStateAthena* Killer, AFortPlayerPawnAthena*, UFortItemDefinition*, EDeathCause, char) |
| `Native::GameMode::ResetPlayerController` | **TODO** | 32.11: 0x7113FD8  void(AFortPlayerControllerAthena*)  APlayerController::Reset |
| `Native::GameMode::SetAISettings` | **TODO** | 32.11: 0x91891A4  void(AFortGameModeAthena*, UAthenaAISettings*) |
| `Native::GameMode::SetGamePhase` | **TODO** | 32.11: 0xA6EFD34  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, EAthenaGamePhase)  (23.10: first arg AFortGameStateAthena*) |
| `Native::GameMode::SetSafeZoneLocations` | **TODO** | 32.11: 0xA6F01CC  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, TArray<FVector>*)  (23.10: AFortGameModeAthena::SafeZoneLocations is an SDK field) |
| `Native::GameMode::SetSafeZoneState` | **TODO** | 32.11: 0x29D24C8  void(AFortSafeZoneIndicator*, EFortSafeZoneState) |
| `Native::GameMode::SpawnDefaultPawnForPatch` | **TODO** | 32.11: 0x6EDBF44  uint16 0x9090 |
| `Native::GameMode::SpecialEventScript_ActivatePhase` | **TODO** | 32.11: 0xC2AA930  void(ASpecialEventScript*, int32 IndexToActivate, float SequenceTimeOffset) |
| `Native::GameMode::StartStreamingAdditionalPlaylistLevel` | **TODO** | 32.11: 0x9A65E50  void(AFortGameStateAthena*, FName PackageName, bool bServerOnly) |
| `Native::GameMode::UpdateCullDistanceServer` | **TODO** | 32.11: 0x94CD838  void(ABuildingActor*) |
| `Native::GameMode::UpdateGamePhaseStep` | **TODO** | 32.11: 0x1E34990  void(UFortGameStateComponent_BattleRoyaleGamePhaseLogic*, float) |
| `VFT::GameMode::NearbyActorsPerception_TickComponent` | **TODO** | 32.11: 0x7B   UActorComponent::TickComponent(float, ELevelTick, FActorComponentTickFunction*) |
| `VFT::GameMode::SpecialActor_Activate` | **TODO** | 32.11: 0x5A   UActorComponent::Activate(bool bReset) |
| `VFT::GameMode::SpecialActor_Deactivate` | **TODO** | 32.11: 0x5B   UActorComponent::Deactivate() |
| `VFT::GameMode::SpecialActor_OnUnregister` | **TODO** | 32.11: 0x69   UActorComponent::OnUnregister() |
| `Member::GameMode::FastArraySerializer_CachedNumItems` | `0xF8` | + CachedNumItemsToConsiderForWriting at 0xFC |
| `Member::GameMode::FastArraySerializer_IDCounter` | `0x50` |  |

## Offsets/Pawn.h: 28 to find, 1 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::Pawn::PlayMontageWaitTarget_TargetDataPolicy` | **TODO** | 32.11: 0x100  EFortAbilityTargetDataPolicy in UFortAbilityTask_PlayMontageWaitTarget (not a UPROPERTY) |
| `Native::Pawn::CanAffordToPlaceBuildableClass` | **TODO** | 32.11: 0xA21CED8  bool(AFortPlayerControllerAthena*, FBuildingClassData) |
| `Native::Pawn::CanGrappleToComponent` | **TODO** | 32.11: 0x91CD05C  bool(AFortOctopusVehicle*, UActorComponent*) |
| `Native::Pawn::CantBuild` | **TODO** | 32.11: 0x9A95ED4  __int64(UWorld*, TSubclassOf<ABuildingActor>&, FVector, FRotator, bool bMirrored, TArray<ABuildingSMActor*>* OutRemove, char* OutReason) |
| `Native::Pawn::ConstructAbilitySpec` | **TODO** | 32.11: 0x7CF6DD0  void(FGameplayAbilitySpec*, const UObject* AbilityCDO, int Level, int InputID, UObject* SourceObject) |
| `Native::Pawn::GetInteractionRequestController` | **TODO** | 32.11: 0x9A9C3AC  AActor*(uint8* Request) |
| `Native::Pawn::GetNPCConversationComponentForInteraction` | **TODO** | 32.11: 0xA17C574  bool(AFortPlayerPawnAthena*, AActor* Controller, UObject** OutComponent) |
| `Native::Pawn::GetValidInteractionRequestController` | **TODO** | 32.11: 0x9A9E29C  AActor*(uint8* Request) |
| `Native::Pawn::GiveAbilityAndActivateOnce` | **TODO** | 32.11: 0x7CBA17C  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle*, FGameplayAbilitySpec*, void* TriggerEventData) |
| `Native::Pawn::K2_OnUnEquip` | **TODO** | 32.11: 0xA684F84  void(AFortWeapon*) |
| `Native::Pawn::OnDamageServer` | **TODO** | 32.11: 0xA150DFC  void(AFortPawn*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&) |
| `Native::Pawn::PayBuildableClassPlacementCost` | **TODO** | 32.11: 0xA24BD50  int(AFortPlayerControllerAthena*, FBuildingClassData) |
| `Native::Pawn::SetPickupTarget` | **TODO** | 32.11: 0x9CDB4C8  void(AFortPickupAthena*, AFortPlayerPawnAthena*, float FlyTime, FVector& Direction, bool bPlayPickupSound) |
| `Native::Pawn::UpdateDBNOInteractCollision` | **TODO** | 32.11: 0x3215E94  void(AFortPlayerPawnAthena*) |
| `VFT::Pawn::Ability_SimulateTargetDataOnServer` | **TODO** | 32.11: 0xAA  void(UFortGameplayAbility*, UAbilitySystemComponent*, uint32 ApplicationTag) |
| `VFT::Pawn::CanBeHoistedFromDBNO` | **TODO** | 32.11: 0x2B9  bool(Hoistee, AController* Hoister) (fallback: IsDBNO and not already carried) |
| `VFT::Pawn::DecoTool_ShouldAllowServerSpawnDeco` | **TODO** | 32.11: 0x1A3  bool(DecoTool, FVector&, FRotator&, ABuildingSMActor*, EBuildingAttachmentType) |
| `VFT::Pawn::DecoTool_SpawnDeco` | **TODO** | 32.11: 0x198  ABuildingSMActor*(DecoTool, TSubclassOf<ABuildingSMActor>&, FVector&, FRotator&, ABuildingSMActor* Attached, EBuildingAttachmentType, int) |
| `VFT::Pawn::Interact_CanInteract` | **TODO** | 32.11: 0x06  bool(Interface*, uint8* Request) (called inside ServerOnAttemptInteract) |
| `VFT::Pawn::Interact_ServerNotifyEndLongUse` | **TODO** | 32.11: 0x10  void(Interface*, AFortPlayerPawnAthena*, bool bUseCompleted) |
| `VFT::Pawn::Interact_ServerNotifyStartLongUse` | **TODO** | 32.11: 0x11  void(Interface*, AFortPlayerPawnAthena*) |
| `VFT::Pawn::Interact_ServerOnAttemptInteract` | **TODO** | 32.11: 0x15  bool(Interface*, uint8* Request) |
| `VFT::Pawn::OnRep_ReplicatedAttachedInfo` | **TODO** | 32.11: 0x103  void(AFortOctopusTowhookAttachableProjectile*) |
| `VFT::Pawn::ServerReviveFromDBNO_Implementation` | **TODO** | 32.11: 0x23A  void(Pawn, AController*) |
| `VFT::Pawn::SetDBNO` | **TODO** | 32.11: 0x199  void(AFortPlayerPawnAthena*, bool) (called with false on revive; fallback sets bIsDBNO + OnRep_IsDBNO) |
| `VFT::Pawn::SetIsInsideSafeZone` | **TODO** | 32.11: 0x271  void(Pawn, bool) |
| `VFT::Pawn::TriggerAbilityFromAnimation` | **TODO** | 32.11: 0x1F9  void(Pawn, UObject* Animation, uint32 ApplicationTag, uint32, bool, uint32) |
| `VFT::Pawn::UpdateOutsideSafeZone` | **TODO** | 32.11: 0x272  void(Pawn) |
| `Member::Pawn::EffectContextHandle_Data` | `0x8` | FGameplayEffectContextHandle::Data (TSharedPtr after the vtable). Engine layout, handle is 0x18 in both 32.11 and 23.10 |

## Offsets/Player.h: 38 to find, 3 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::Player::Pawn_LastEquippedItemGuid` | **TODO** | 32.11: &AFortPawn::VehicleInputComponent - 0x20  FGuid last equipped item (no SDK field in 23.10) |
| `Member::Player::TeamInfo_Place` | **TODO** | 32.11: 0x410  int32 placement on AFortTeamInfoAthena (0 = derived from teammates' Place) |
| `Native::Player::AssignItemEntry` | **TODO** | 32.11: 0x1BC5450  FFortItemEntry* FFortItemEntry::operator=(FFortItemEntry*, const FFortItemEntry*) |
| `Native::Player::BeginSpectating` | **TODO** | 32.11: 0xA2C9730  void(AFortPlayerStateZone*, AFortPlayerStateZone*) |
| `Native::Player::BotEquipBestWeapon` | **TODO** | 32.11: 0xA779BA0  void(AFortAthenaAIBotController*, bool) |
| `Native::Player::CanAffordToPlaceBuildableClass` | **TODO** | 32.11: 0xA21CED8  bool(AFortPlayerController*, FBuildingClassData, bool) |
| `Native::Player::CantBuild` | **TODO** | 32.11: 0x9A95ED4  int64(UWorld*, TSubclassOf<AActor>&, FVector, FRotator, bool, TArray<ABuildingSMActor*>*, char*) |
| `Native::Player::ClientOnPawnDied` | **TODO** | 32.11: 0xA2936BC  void(AFortPlayerControllerZone*, FFortPlayerDeathReport&) |
| `Native::Player::ConstructAbilitySpec` | **TODO** | 32.11: 0x7CF6DD0  void(FGameplayAbilitySpec*, const UObject* Ability, int Level, int InputID, UObject* SourceObject) |
| `Native::Player::ConstructItemEntry` | **TODO** | 32.11: 0x1BC4DB4  FFortItemEntry* FFortItemEntry::FFortItemEntry(FFortItemEntry*) |
| `Native::Player::DestroyItemEntry` | **TODO** | 32.11: 0x1BC5354  void FFortItemEntry::~FFortItemEntry(FFortItemEntry*) |
| `Native::Player::FinishedTargetSpline` | **TODO** | 32.11: 0x2878094  bool(AFortPickup*) |
| `Native::Player::GetPlayerViewPoint` | **TODO** | 32.11: 0x1C9AC68  void(APlayerController*, FVector&, FRotator&) |
| `Native::Player::GetTeamMembers` | **TODO** | 32.11: 0x927AA08  TArray<TWeakObjectPtr<AFortPlayerStateAthena>>*(AFortPlayerStateAthena*) |
| `Native::Player::GiveAbilityAndActivateOnce` | **TODO** | 32.11: 0x7CBA17C  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle*, FGameplayAbilitySpec*, const FGameplayEventData*) |
| `Native::Player::GivePickupTo` | **TODO** | 32.11: 0x9CD6F20  void(AFortPickup*, IFortInventoryOwnerInterface*, bool bDestroyAfterPickup) |
| `Native::Player::InitializePlayerGameplayAbilities` | **TODO** | 32.11: 0x9A8894C  void(IFortAbilitySystemInterface*) |
| `Native::Player::OnPawnDied` | **TODO** | 32.11: 0x921754C  void(AFortPlayerControllerAthena*, AFortPawn*, float, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AActor*) |
| `Native::Player::PayBuildableClassPlacementCost` | **TODO** | 32.11: 0xA24BD50  int32(AFortPlayerController*, FBuildingClassData) |
| `Native::Player::RemoveInventoryItem` | **TODO** | 32.11: 0xA251E20  bool AFortPlayerController::RemoveInventoryItem(IFortInventoryOwnerInterface*, FGuid&, int32, bool, bool) |
| `Native::Player::ReplaceBuildingActor` | **TODO** | 32.11: 0x9538A78  ABuildingSMActor*(ABuildingSMActor*, uint32, TSubclassOf<ABuildingSMActor>&, uint32, int32, bool, AFortPlayerController*) |
| `Native::Player::SetPickupItems` | **TODO** | 32.11: 0x9CDB314  void(AFortPickup*, FFortItemEntry*, TArray<FFortItemEntry>*, uint8 SourceType, bool, uint8 SpawnSource) |
| `Native::Player::SetServerTimeForRespawn` | **TODO** | 32.11: 0x9228C1C  void(AFortPlayerControllerAthena*, float) |
| `Native::Player::StartEndGamePhaseTeam` | **TODO** | 32.11: 0x918EFF4  bool(AFortGameModeAthena*, uint8, AFortPlayerStateAthena*, int32, APawn*, UFortWeaponItemDefinition*, EDeathCause) |
| `Native::Player::StartRespawnTimer` | **TODO** | 32.11: 0x9228A2C  void(AFortPlayerControllerAthena*, float, bool) |
| `Native::Player::StartRespawnTimerCall` | **TODO** | 32.11: 0x925B829  call site, rel32 at +1 patched to StartRespawnTimer |
| `VFT::Player::Controller_ChangeState` | **TODO** | 32.11: 0xED   void(AController*, FName) |
| `VFT::Player::InventoryOwner_RemoveInventoryItem` | **TODO** | 32.11: 0x3D  bool(IFortInventoryOwnerInterface*, FGuid&, int32, bool, bool) |
| `VFT::Player::Pawn_ApplyCosmeticLoadout` | **TODO** | 32.11: 0x29E  void(APawn*, const FFortAthenaLoadout*, bool, UObject*) |
| `VFT::Player::PC_AcknowledgePossession` | **TODO** | 32.11: 0x135  void(APlayerController*, APawn*) called on the AFortPlayerController CDO vtable |
| `VFT::Player::PCAthena_RestorePC` | **TODO** | 32.11: 0x283  restored to AFortPlayerController's implementation |
| `VFT::Player::PCAthena_RestoreZone0` | **TODO** | 32.11: 0x12D  restored to AFortPlayerControllerZone's implementation |
| `VFT::Player::PCAthena_RestoreZone1` | **TODO** | 32.11: 0x28C  restored to AFortPlayerControllerZone's implementation |
| `VFT::Player::PCAthena_ServerSpectateActor` | **TODO** | 32.11: 0x48C  void(AFortPlayerControllerAthena*, AActor*, bool) |
| `VFT::Player::WorldItem_OnAddedToInventory` | **TODO** | 32.11: 0xB2  bool(UFortWorldItem*, IFortInventoryOwnerInterface*) |
| `VFT::Player::WorldItem_OnRemovedFromInventory` | **TODO** | 32.11: 0xB3  bool(UFortWorldItem*, IFortInventoryOwnerInterface*, uint32 Count) |
| `VFT::Player::WorldItem_SetLoadedAmmo` | **TODO** | 32.11: 0xC4  bool(UFortWorldItem*, int) |
| `VFT::Player::WorldItem_SetPhantomReserveAmmo` | **TODO** | 32.11: 0xC5  bool(UFortWorldItem*, unsigned int) |
| `Member::Player::FastArray_CachedNumItems` | `0xF8` |  |
| `Member::Player::FastArray_CachedNumItemsToConsiderForWriting` | `0xFC` |  |
| `Member::Player::FastArray_IDCounter` | `0x50` |  |

## Offsets/Plugins.h: 38 to find, 0 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::Plugins::ConversationInstance_bConversationStarted` | **TODO** | 32.11: 0x198  bool                                   (likely 0x1A0) |
| `Member::Plugins::ConversationInstance_ClientBranchPoints` | **TODO** | 32.11: 0x160  TArray<FCheckpoint>                    (likely 0x168) |
| `Member::Plugins::ConversationInstance_ConversationRNG` | **TODO** | 32.11: 0x190  FRandomStream                          (likely 0x198) |
| `Member::Plugins::ConversationInstance_CurrentBranchPoint` | **TODO** | 32.11: 0xE8   FConversationBranchPoint               (likely 0xE8) |
| `Member::Plugins::ConversationInstance_CurrentBranchPoints` | **TODO** | 32.11: 0x170  TArray<FConversationBranchPoint>       (likely 0x178) |
| `Member::Plugins::ConversationInstance_CurrentUserChoices` | **TODO** | 32.11: 0x40   TArray<FClientConversationOptionEntry> (likely 0x40) |
| `Member::Plugins::ConversationInstance_ScopeStack` | **TODO** | 32.11: 0x180  TArray<FConversationChoiceReference>   (likely 0x188) |
| `Member::Plugins::ConversationInstance_StartingBranchPoint` | **TODO** | 32.11: 0x70   FConversationBranchPoint               (likely 0x68) |
| `Member::Plugins::ConversationInstance_StartingEntryGameplayTag` | **TODO** | 32.11: 0x68   FGameplayTag                           (likely 0x60) |
| `Member::Plugins::ConversationRegistry_EntryTagToEntryList` | **TODO** | 32.11: 0x150  TMap<FGameplayTag, TArray<FGuid>> |
| `Member::Plugins::MinimalCueProxy_LastSourceArrayReplicationKey` | **TODO** | 32.11: 0x2C8  int32 |
| `Member::Plugins::MinimalCueProxy_ReplicatedLocationsInline` | **TODO** | 32.11: 0x90   TArray<FVector_NetQuantize, TInlineAllocator<16>> inline storage |
| `Member::Plugins::MinimalCueProxy_ReplicatedLocationsNum` | **TODO** | 32.11: 0x218  ArrayNum (heap pointer at -8, ArrayMax at +4) |
| `Member::Plugins::MinimalCueProxy_ReplicatedTagsInline` | **TODO** | 32.11: 0x40   TArray<FGameplayTag, TInlineAllocator<16>> inline storage |
| `Member::Plugins::MinimalCueProxy_ReplicatedTagsNum` | **TODO** | 32.11: 0x88   ArrayNum (heap pointer at -8, ArrayMax at +4) |
| `Native::Plugins::AbilitySystemComponent_InternalTryActivateAbility` | **TODO** | 32.11: 0x7CBB438  bool(UAbilitySystemComponent*, FGameplayAbilitySpecHandle, FPredictionKey, UGameplayAbility**, void* OnEnded, const FGameplayEventData*) |
| `Native::Plugins::ConversationRegistry_TryGetRuntimeNodeFromGUID` | **TODO** | 32.11: 0x8A005B0  UConversationNode*(UConversationRegistry*, const FGuid*, UConversationDatabase*) |
| `Native::Plugins::ConversationTaskNode_CheckRequirements` | **TODO** | 32.11: 0x89FD158  EConversationRequirementResult(UConversationTaskNode*, const FConversationContext*) |
| `Native::Plugins::ConversationTaskNode_GenerateChoicesForDestinations` | **TODO** | 32.11: 0x89FEB04  void(TArray<FConversationBranchPoint>*, const FConversationContext*, const TArray<FGuid>*) |
| `Native::Plugins::LivingWorldManager_DisablePointProvider` | **TODO** | 32.11: 0xB4B9FB4  void(UFortAthenaLivingWorldManager*, const UObject* PointProvider) |
| `Native::Plugins::LivingWorldManager_EnablePointProvider` | **TODO** | 32.11: 0xB4BA5E4  void(UFortAthenaLivingWorldManager*, const UObject* PointProvider) |
| `Native::Plugins::LivingWorldPointProvider_RegisterToLivingWorldManager` | **TODO** | 32.11: 0xB4E282C  void(IFortAthenaLivingWorldPointProviderInterface*, UObject* PointProvider) |
| `VFT::Plugins::AbilitySystemComponent_HandleGameplayEvent` | **TODO** | 32.11: 0xE3   int32(UAbilitySystemComponent*, FGameplayTag, const FGameplayEventData*) (UFortAbilitySystemComponentAthena CDO) |
| `VFT::Plugins::AbilitySystemComponent_InternalServerTryActivateAbility` | **TODO** | 32.11: 0x11D  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle, bool InputPressed, const FPredictionKey*, const FGameplayEventData*) |
| `VFT::Plugins::Actor_BeginPlay` | **TODO** | 32.11: 0x74  void(AActor*) (AFortTeamMemberPedestal gets AActor's) |
| `VFT::Plugins::ConversationChoiceNode_NotifyChoicePickedByUser` | **TODO** | 32.11: 0x5E  void(UConversationChoiceNode*, const FConversationContext*, const FClientConversationOptionEntry*) |
| `VFT::Plugins::ConversationInstance_OnConversationEnded` | **TODO** | 32.11: 0x5A  void(UConversationInstance*) |
| `VFT::Plugins::ConversationInstance_OnConversationStarted` | **TODO** | 32.11: 0x59  void(UConversationInstance*) |
| `VFT::Plugins::ConversationTaskNode_GatherChoices` | **TODO** | 32.11: 0x63  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*) (UConversationLinkNode overrides it) |
| `VFT::Plugins::ConversationTaskNode_GatherDynamicChoices` | **TODO** | 32.11: 0x65  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*) (UFortConversationTaskNode_SellItem) |
| `VFT::Plugins::ConversationTaskNode_GatherStaticExtraData` | **TODO** | 32.11: 0x5D  void(UConversationTaskNode*, const FConversationContext*, TArray<FConversationNodeParameterPair>*) (_Implementation) |
| `VFT::Plugins::ConversationTaskNode_GenerateNextChoices` | **TODO** | 32.11: 0x62  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*) |
| `VFT::Plugins::FortConversationTaskNode_CanPreviewChoice` | **TODO** | 32.11: 0x68  bool(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*) |
| `VFT::Plugins::FortConversationTaskNode_GatherPreviewExtraData` | **TODO** | 32.11: 0x69  void(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*, TArray<FConversationNodeParameterPair>*) |
| `VFT::Plugins::LivingWorldManager_OnRegister` | **TODO** | 32.11: 0x68  void(UFortAthenaLivingWorldManager*) (UActorComponent::OnRegister) |
| `VFT::Plugins::LivingWorldManager_TickComponent` | **TODO** | 32.11: 0x7B  void(UFortAthenaLivingWorldManager*, float, ELevelTick, FActorComponentTickFunction*) |
| `VFT::Plugins::LivingWorldPointProvider_DisablePointProvider` | **TODO** | 32.11: 0xC   void(IFortAthenaLivingWorldPointProviderInterface*) (interface vtable) |
| `VFT::Plugins::LivingWorldPointProvider_EnablePointProvider` | **TODO** | 32.11: 0xB   void(IFortAthenaLivingWorldPointProviderInterface*) (interface vtable) |

## Offsets/Quests.h: 45 to find, 2 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::Quests::GameModeAthena_EventTournamentIds` | **TODO** | 32.11: 0xE78  FEventTournamentIds |
| `Member::Quests::McpProfile_OnAthenaRewardResult` | **TODO** | 32.11: 0x4E8  multicast delegate (const FAthenaRewardResult&) on UFortMcpProfileAthena |
| `Member::Quests::QuestManager_OnStatEvent` | **TODO** | 32.11: 0x140  stat event delegate passed to BroadcastStatEvent |
| `Member::Quests::QuestManagerComponentAthena_OnXPEvent` | **TODO** | 32.11: 0x3E8  TArray<FScriptDelegate> |
| `Member::Quests::QuestManagerComponentAthena_OnXpUpdated` | **TODO** | 32.11: 0x3F8  TArray<FScriptDelegate> |
| `Member::Quests::RegisteredPlayerInfo_PlayerController` | **TODO** | 32.11: 0x21C  TWeakObjectPtr<AController> in UFortRegisteredPlayerInfo |
| `Member::Quests::VictoryCrowns_bGrantOnExitAircraft` | **TODO** | 32.11: 0x132  bool |
| `Member::Quests::VictoryCrowns_PlaylistSupport` | **TODO** | 32.11: 0xA8   arg of CurrentPlaylistSupportsVictoryCrowns |
| `Native::Quests::AddUObject` | **TODO** | 32.11: 0x7FBBC00  void(void* MulticastDelegate, uint64* Handle, UObject*, void(*)(AFortPlayerControllerAthena*, const FAthenaRewardResult&)) |
| `Native::Quests::AllocateDelegateInstance` | **TODO** | 32.11: 0x27E8A98  uint8*(int32 Size, FNativeDelegate*) |
| `Native::Quests::BroadcastStatEvent` | **TODO** | 32.11: 0x5B6C24C  void(void* Delegate, FFortQuestStatEvent*, void*) |
| `Native::Quests::BroadcastVerbMessage` | **TODO** | 32.11: 0xA60BCB8  __int64(UObject* Author, FVerbMessageView*) |
| `Native::Quests::ConstructDedicatedServerUrlContext` | **TODO** | 32.11: 0x1AC3E9C  void(FDedicatedServerUrlContext*, FNativeDelegate*) |
| `Native::Quests::ConstructQuestManagerDelegateInstance` | **TODO** | 32.11: 0xA3410AC  void(uint8* Instance, UFortQuestManager*) |
| `Native::Quests::ConstructStatEvent` | **TODO** | 32.11: 0xA3B65C0  FFortQuestStatEvent*(FFortQuestStatEvent*, Type, UObject*, Tags* x3, FDataTableRowHandle*, FName, int32, FGuid*) |
| `Native::Quests::CurrentPlaylistSupportsVictoryCrowns` | **TODO** | 32.11: 0xC818DD4  bool(void* Component + Member VictoryCrowns_PlaylistSupport)  (fallback: DoesDataTableRowExist) |
| `Native::Quests::DestroyDelegate` | **TODO** | 32.11: 0x16E0B28  void(FNativeDelegate*) |
| `Native::Quests::DestroyStatEvent` | **TODO** | 32.11: 0x925181C  void(FFortQuestStatEvent*) |
| `Native::Quests::DestroyUrlContext` | **TODO** | 32.11: 0x4B78DC0  void(FDedicatedServerUrlContext*) |
| `Native::Quests::DisablePartialQS1InNonCampaign` | **TODO** | 32.11: 0x12F01AA8 uint8** (cvar fort.DisablePartialQS1InNonCampaign) |
| `Native::Quests::DoesObjectiveMatchStatEvent` | **TODO** | 32.11: 0xA32D6F0  bool(FFortMcpQuestObjectiveInfo*, FFortQuestStatEvent*, FString* Context) |
| `Native::Quests::DoesObjectiveStatHandleMatch` | **TODO** | 32.11: 0x21ECF80  bool(FDataTableRowHandle*, FDataTableRowHandle*) |
| `Native::Quests::FindTournamentSession` | **TODO** | 32.11: 0xA108D5C  FSharedRef*(UFortTournamentManager*, FSharedRef* Out, const FString* EventId, const FString* WindowId) |
| `Native::Quests::GetEventTemplate` | **TODO** | 32.11: 0xA10F858  FSharedRef*(void* Session, FSharedRef* Out) |
| `Native::Quests::GetPlacementPointsChange` | **TODO** | 32.11: 0xA111848  int32(void* Template, void*, int32 OldPlace, int32 NewPlace) |
| `Native::Quests::GetProductTag` | **TODO** | 32.11: 0x9D70C74  FGameplayTag*(FGameplayTag* Out, UObject* Context) |
| `Native::Quests::GetSingleItemInstanceByTemplate` | **TODO** | 32.11: 0xAD8AE1C  UFortVictoryCrownAccountItem*(UFortMcpProfile*, const FStringView* TemplateId) |
| `Native::Quests::GetSubjectTags` | **TODO** | 32.11: 0x30DB558  void(UObject*, FGameplayTagContainer*)  (fallback: IGameplayTagAssetInterface) |
| `Native::Quests::GetVerbContextTags` | **TODO** | 32.11: 0x30DB518  void(UObject*, FGameplayTagContainer*) |
| `Native::Quests::HandleQuestUpdate` | **TODO** | 32.11: 0xA34FE2C  void(UFortQuestManager*, uint8* Result, int32 SaveId) |
| `Native::Quests::IsCompatibleWithProduct` | **TODO** | 32.11: 0xA3396D8  bool(UFortQuestItemDefinition*, UObject*, FGameplayTag*) |
| `Native::Quests::IsObjectiveInStage` | **TODO** | 32.11: 0xA338C04  bool(FFortMcpQuestObjectiveInfo*, int32 Stage, UFortQuestItemDefinition*) |
| `Native::Quests::ProcessPendingStatEvents` | **TODO** | 32.11: 0xA353748  FFortQuestSaveRequest*(UFortQuestManager*) |
| `Native::Quests::QueueStatEvent` | **TODO** | 32.11: 0xA353AB8  void(UFortQuestManager*, EFortQuestObjectiveStatEvent, UObject*, FGameplayTagContainer* Target, * Source, * Context, FDataTableRowHandle*, FName, int32) |
| `Native::Quests::ReapplyPendingChanges` | **TODO** | 32.11: 0xA357B90  void(UFortQuestManager*) |
| `Native::Quests::SendStatEventWithTags` | **TODO** | 32.11: 0xA356B68  void(UFortQuestManager*, Type, UObject*, Tags* Target, * Source, * Context, int32)  (fallback: SendCustomStatEventWithTags UFunction) |
| `Native::Quests::SetSubject` | **TODO** | 32.11: 0x30DB38C  void(FSubjectTagsPair*, UObject*) |
| `Native::Quests::SetVerbAuthor` | **TODO** | 32.11: 0x30DB374  void(FVerbMessage*, UObject*) |
| `Native::Quests::SharedRefDestructor` | **TODO** | 32.11: 0x14EAAD8  void(FSharedRef*) |
| `Native::Quests::VictoryCrowns_AwardsEnabled` | **TODO** | 32.11: 0x12C67B51 bool |
| `Native::Quests::VictoryCrowns_CacheAccountDataEnabled` | **TODO** | 32.11: 0x12C67B50 bool |
| `Native::Quests::VictoryCrowns_InitialGrantEnabled` | **TODO** | 32.11: 0x12C67B52 bool |
| `Native::Quests::VictoryCrowns_RoyalRoyaleEmoteEnabled` | **TODO** | 32.11: 0x12C67B53 bool |
| `VFT::Quests::GameState_UpdateMatchAbandonState` | **TODO** | 32.11: 0xC6 on UFortGameStateComponent_BattleRoyaleGamePhaseLogic (void(This, AFortPlayerStateAthena*)); 23.10 phase logic is on AFortGameStateAthena |
| `VFT::Quests::VictoryCrowns_BeginPlay` | **TODO** | 32.11: 0x78  UActorComponent::BeginPlay |
| `Member::Quests::FastArraySerializer_CachedNumItems` | `0xF8` | + CachedNumItemsToConsiderForWriting at 0xFC |
| `Member::Quests::FastArraySerializer_IDCounter` | `0x50` |  |

## Offsets/World.h: 63 to find, 0 set

| Entry | 23.10 value | 32.11 value / signature |
|---|---|---|
| `Member::World::EffectContextHandle_Data` | **TODO** | 32.11: 0x8    FGameplayEffectContext* inside FGameplayEffectContextHandle |
| `Member::World::GameMode_SpawnMachineDelegate` | **TODO** | 32.11: 0x1428 multicast delegate the spawn machine unbinds from |
| `Member::World::PlayerController_RespawnTimerHandle` | **TODO** | 32.11: 0x3600 FTimerHandle on AFortPlayerControllerAthena |
| `Member::World::Sentry_FixedRotationGoal` | **TODO** | 32.11: 0xBE0  FRotator (non-replicated copy) |
| `Member::World::Sentry_ReturnToIdleTimerHandle` | **TODO** | 32.11: 0xC78  FTimerHandle |
| `Member::World::ServerLongInteractInfo_StartTime` | **TODO** | 32.11: 0x8    float inside FServerLongInteractInfo (23.10 SDK: Pad_8) |
| `Member::World::WeaponSeatDefinition_Weapon` | **TODO** | 32.11: 0x3C   TWeakObjectPtr<AFortWeapon> |
| `Member::World::WeaponSeatDefinition_WeaponItem` | **TODO** | 32.11: 0x34   TWeakObjectPtr<UFortWorldItem> (23.10 SDK: inside Pad_31) |
| `Member::World::WeaponUpgrade_PendingEntry` | **TODO** | 32.11: 0xD50  FFortItemEntry, followed by a bool (pending valid) |
| `Native::World::AbsorbDamageIntoDamagablePart` | **TODO** | 32.11: 0xB525578  void(AFortAthenaVehicle*, float&, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AFortPlayerPawn*) |
| `Native::World::AddToAlivePlayers` | **TODO** | 32.11: 0x91769C0  void(AFortGameModeAthena*, AFortPlayerControllerAthena*) |
| `Native::World::BroadcastNotifyBuildingNetCullDistChange` | **TODO** | 32.11: 0x521A444  void(FMulticastDelegate*, ABuildingActor*, float CullDistance) |
| `Native::World::BuildingNetCullDistChangeDelegate` | **TODO** | 32.11: 0x12C5E1F0 global multicast delegate the detour filters on |
| `Native::World::ContainerSpawnLoot` | **TODO** | 32.11: 0x94CCD48  bool ABuildingContainer::SpawnLoot(ABuildingContainer*) |
| `Native::World::EndSpectating` | **TODO** | 32.11: 0x27DFD2C  void(AFortPlayerStateZone*) |
| `Native::World::EnterAircraft` | **TODO** | 32.11: 0x965F1E0  void(UFortControllerComponent_Aircraft*, AActor* Aircraft) |
| `Native::World::EquipVehicleWeapon` | **TODO** | 32.11: 0xA610714  void(UFortVehicleSeatWeaponComponent*, AFortPlayerPawn*, FWeaponSeatDefinition*, int32 ItemLevel) |
| `Native::World::GetUpgradeCost` | **TODO** | 32.11: 0x950FA64  int32(const ABuildingItemWeaponUpgradeActor*, const EFortWeaponUpgradeCosts*) |
| `Native::World::GetValidInteractionRequestController` | **TODO** | 32.11: 0x9A9E29C  AActor*(uint8* InteractionRequest) |
| `Native::World::GetVehicleBulletCollisionComponent` | **TODO** | 32.11: 0x5B9B1EC  UPrimitiveComponent*(AFortAthenaVehicle*) |
| `Native::World::GetVehicleModConfig` | **TODO** | 32.11: 0x9BCADB8  UFortVehicleModConfig*(IFortVehicleInterface*, const FGameplayTag*) |
| `Native::World::InternalConvertPawn` | **TODO** | 32.11: 0x96ECAB0  void*(UFortPawnComponent_Convert*, AFortPlayerPawnAthena*, UFortPawnComponent_Convert*) |
| `Native::World::IsWeaponInDataTable` | **TODO** | 32.11: 0x9511C24  FWeaponUpgradeItemRow*(const UItemDefinitionBase*, EFortWeaponUpgradeDirection) |
| `Native::World::MulticastDelegateRemoveAll` | **TODO** | 32.11: 0x16E075C  void(FMulticastDelegate*, UObject*) |
| `Native::World::OnAuthorityRandomUpgradeApplied` | **TODO** | 32.11: 0x94C7DCC  void(ABuildingContainer*, FName& UpgradeTierGroup) |
| `Native::World::RefreshDamageablePartsInternal` | **TODO** | 32.11: 0x2BAF940  void(AFortAthenaVehicle*, const TArray<FVehicleDamageablePart>& Prev) |
| `Native::World::RemovePlayerIdForResurrection` | **TODO** | 32.11: 0x943A414  void(UAthenaResurrectionComponent*, const FUniqueNetIdRepl&) |
| `Native::World::RepairAllDamageableParts` | **TODO** | 32.11: 0x2BAF42C  void(AFortAthenaVehicle*, float) |
| `Native::World::ResurrectNextPlayerCall` | **TODO** | 32.11: 0x951ACF0  call site, rel32 at +3 redirected to ResurrectNextPlayer |
| `Native::World::SelectAndSetupMyBuildingLevel` | **TODO** | 32.11: 0x94EFF0C  bool(ABuildingFoundation*, void*) |
| `Native::World::SentryIdleRestartCall` | **TODO** | 32.11: 0x5ACEECA  call site, rel32 at +3 redirected to IdleRestart |
| `Native::World::SentryIdleRotationRenderGate` | **TODO** | 32.11: 0x12C5E30C uint8 global |
| `Native::World::SentryReturnToIdleCallA` | **TODO** | 32.11: 0x94F6FD4  call site, rel32 at +3 redirected to ReturnToIdle |
| `Native::World::SentryReturnToIdleCallB` | **TODO** | 32.11: 0x94E8CA4  call site, rel32 at +3 redirected to ReturnToIdle |
| `Native::World::SetCullDistanceOverride` | **TODO** | 32.11: 0x7059998  void(AActor*, float CullDistanceSquared) |
| `Native::World::SetIsDoorOpen` | **TODO** | 32.11: 0x955C49C  void(ABuildingWall*, EDoorOpenStyle, TWeakObjectPtr<APawn>) |
| `Native::World::SetResurrectingNow` | **TODO** | 32.11: 0x943B638  void(UAthenaResurrectionComponent*, bool, bool) |
| `Native::World::SetSpawnMachineState` | **TODO** | 32.11: 0x951BC84  void(ABuildingGameplayActorSpawnMachine*, ESpawnMachineState) |
| `Native::World::ShouldSelfSpawnVehicle` | **TODO** | 32.11: 0x9163780  bool(AFortAthenaVehicleSpawner*) |
| `Native::World::SMActorOnDamageServer` | **TODO** | 32.11: 0x94C7EE0  void(ABuildingSMActor*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&) |
| `Native::World::StreamInMyBuilding` | **TODO** | 32.11: 0x94F3928  void(ABuildingFoundation*, bool) |
| `Native::World::VehicleModApplyToVehicleInternal` | **TODO** | 32.11: 0xA60996C  void(UFortVehicleModConfig*, IFortVehicleInterface*) |
| `Native::World::VehicleModRemoveFromVehicleInternal` | **TODO** | 32.11: 0xA61B2A0  void(UFortVehicleModConfig*, IFortVehicleInterface*) |
| `Native::World::VehiclePostInitializeComponents` | **TODO** | 32.11: 0x14E2328  void(AFortAthenaVehicle*) |
| `VFT::World::BuildingContainer_BeginPlay` | **TODO** | 32.11: 0x74   AActor::BeginPlay |
| `VFT::World::EffectContext_GetHitResult` | **TODO** | 32.11: 0x19   FFortGameplayEffectContext vft, void(Ctx, AActor*, AActor*, FHitResult*, FVector*) |
| `VFT::World::Interact_OnEndLongUse` | **TODO** | 32.11: 0x10   IFortInteractInterface vft, void(void*, AActor* Pawn, bool bUseCompleted) |
| `VFT::World::Interact_OnStartLongUse` | **TODO** | 32.11: 0x11   IFortInteractInterface vft, void(void*, AActor* Pawn) |
| `VFT::World::Interact_ServerOnAttemptInteract` | **TODO** | 32.11: 0x15   IFortInteractInterface vft, bool(void*, uint8* Request) |
| `VFT::World::ItemCollector_FillVendingMachine` | **TODO** | 32.11: 0x195 |
| `VFT::World::Openable_Close` | **TODO** | 32.11: 0x1    IOpenableInterface vft, Close_Implementation(AController*) |
| `VFT::World::Openable_Open` | **TODO** | 32.11: 0x2    IOpenableInterface vft, Open_Implementation(AController*, bool) |
| `VFT::World::Sentry_BeginPlay` | **TODO** | 32.11: 0x74   AActor::BeginPlay |
| `VFT::World::Sentry_HandleDamaged` | **TODO** | 32.11: 0x139  ABuildingActor damage handler |
| `VFT::World::Sentry_Tick` | **TODO** | 32.11: 0xA0   AActor::Tick |
| `VFT::World::Vehicle_AbsorbDamageIntoDamagablePart` | **TODO** | 32.11: 0x23A |
| `VFT::World::Vehicle_BreakDamageablePart` | **TODO** | 32.11: 0x231  AFortAthenaVehicle, stubbed (ret) in the CDO |
| `VFT::World::Vehicle_RepairAllDamageableParts` | **TODO** | 32.11: 0x233 |
| `VFT::World::Vehicle_RepairDamageablePart` | **TODO** | 32.11: 0x232 |
| `VFT::World::VehicleInterface_ApplyVehicleMod` | **TODO** | 32.11: 0x3A   stubbed (ret) |
| `VFT::World::VehicleInterface_CanApplyMod` | **TODO** | 32.11: 0x39   IFortVehicleInterface vft, bool(void*, const FGameplayTag*) |
| `VFT::World::VehicleInterface_RemoveVehicleMod` | **TODO** | 32.11: 0x3B   stubbed (ret) |
| `VFT::World::WeaponUpgrade_GrantOutput` | **TODO** | 32.11: 0x194  void(Bench, AFortPlayerControllerAthena*, const UFortItemDefinition*) |



