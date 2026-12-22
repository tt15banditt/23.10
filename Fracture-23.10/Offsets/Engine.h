#pragma once

/*
* Engine: LaunchWindows, World, NetDriver, ReplaySubsystem, GameStateBase, TimerManager, RecastNavMesh, FortEngine, FortGameModeZone, McpProfileGroup, FortTeamInfo
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::Engine
{
	// ---- LaunchWindows
	inline constexpr uint64 GetGameCommandLine            = 0x0; // 32.11: 0x1AE85B0  wchar_t*()  (FCommandLine::Get buffer)
	inline constexpr uint64 Strncat                       = 0x0; // 32.11: 0x29866B8  wchar_t*(wchar_t* Dest, const wchar_t* Src, int32 MaxLen)
	inline constexpr uint64 LaunchGlobalInt32             = 0x0; // 32.11: 0x12C4E6D0 int32 global, set to 2 before the Initters
	inline constexpr uint64 LaunchGlobalBool              = 0x0; // 32.11: 0x12DDB468 bool global, set to false before the Initters
	inline constexpr uint64 LaunchGlobalUInt32            = 0x0; // 32.11: 0x12F2F6F0 uint32 global, set to 1 before the Initters
	inline constexpr uint64 PostInitGlobalBoolFalse       = 0x0; // 32.11: 0x12D4E1CA bool global, set to false after the Initters
	inline constexpr uint64 PostInitGlobalBoolTrue        = 0x0; // 32.11: 0x12D4E166 bool global, set to true after the Initters
	inline constexpr uint64 UrlDefaultPort                = 0x0; // 23.10 only: FURL::UrlConfig.DefaultPort (int32), written when Config Port != 7777 and the engine listens itself
	inline constexpr uint64 RetPatch1                     = 0x0; // 32.11: 0xA0E8124  uint8 0xC3 (ret)
	inline constexpr uint64 RetPatch2                     = 0x0; // 32.11: 0x403B258  uint8 0xC3
	inline constexpr uint64 RetPatch3                     = 0x0; // 32.11: 0x4336B38  uint8 0xC3
	inline constexpr uint64 RetPatch4                     = 0x0; // 32.11: 0x4336BAC  uint8 0xC3
	inline constexpr uint64 RetPatch5                     = 0x0; // 32.11: 0xC6A3B28  uint8 0xC3
	inline constexpr uint64 RetPatch6                     = 0x0; // 32.11: 0xA0A47F0  uint8 0xC3
	// 23.10: player reservation validator, bool(Session, PlayerController?, bool, FString* OutError). Returns false with "No reservation in game."
	// (or "...in game, spectator only") and both callers (0xF4E7E0, 0x897B2E8) then log "Validation Failure: %s. kicking %s" and kick the joining player.
	inline constexpr uint64 ReturnOnePatch1               = 0x8984E54; // 32.11: 0x9EFA710  uint32 0xC0FFC031 + uint8 0xC3 at +4 (xor eax,eax; inc eax; ret)
	inline constexpr uint64 ReturnOnePatch2               = 0x0; // 32.11: 0x9F10000  same
	inline constexpr uint64 ReturnOnePatch3               = 0x0; // 32.11: 0x9210FC8  same
	inline constexpr uint64 JccPatch85                    = 0x0; // 32.11: 0x1E349CB  uint8 0x85 (je -> jne)
	inline constexpr uint64 JmpPatchEB                    = 0x0; // 32.11: 0x3425033  uint8 0xEB (jcc -> jmp)
	inline constexpr uint64 MovAlOnePatch                 = 0x0; // 32.11: 0x1B555CB  uint16 0x01B0 (mov al,1) + uint32 0x90909090 at +2
	inline constexpr uint64 PostOpenPatch84               = 0x0; // 32.11: 0x727C6C7  uint8 0x84, applied after the map open

	// ---- World
	// UWorld::AttemptDeriveFromURL (ENetMode(const UWorld*)): GEngine (0x4E7780E0) -> GetWorldContextFromWorld, returns NM_Standalone by default.
	// Required in 23.10: this client build compiles UWorld::GetNetMode (0xF2AB58) to "NetDriver ? NM_Client : DemoNetDriver ? ... : jmp AttemptDeriveFromURL",
	// so once SetupNetDriver creates the GameNetDriver every check says NM_Client and code reads NetDriver->ServerConnection (null) -> crash at null+0x134.
	// Hooked to return 1 (NM_DedicatedServer); PatchAllNetModes removes the "cmp [World+0x38],0 / je" NetDriver shortcut in every caller. 32.11: 0x2196B08
	inline constexpr uint64 AttemptDeriveFromURL          = 0x0FD5780;
	inline constexpr uint64 WorldNetModePatch             = 0x0; // 32.11: 0x338C8F8  uint8 1
	// 23.10 only: FLevelUtils::IsServerStreamingLevelVisible(UWorld*, const FUpdateLevelVisibilityLevelInfo&).
	// "if (!World->SupportsMakingVisibleTransactionRequests()) return true; if (!World->ServerStreamingLevelsVisibility) return false; return ...->Contains(PackageName)".
	// ServerStreamingLevelsVisibility (UWorld+0xC0) is only spawned by UWorld::Listen, which is server code this client build compiles out,
	// so it stays null and the server refuses every client "may I make this cell visible" request (wp.Runtime.UseMakingVisibleTransactionRequests=1):
	// the client sits on "In warmup mode and levels are still streaming in" until the bus. The server already activates every cell
	// (wp.Runtime.EnableServerStreaming=2 -> off in a cooked build), so it is patched to "mov al,1; ret". Only caller: UNetConnection::UpdateLevelVisibilityInternal (0x9CA7DEC).
	inline constexpr uint64 IsServerStreamingLevelVisible = 0x9C7CB10;
	// 23.10 only: in UWorld::SpawnActor (0xFD93F4) CanCreateInCurrentContext is compiled down to Template->NeedsLoadForClient()
	// (vfunc +0x108) followed by "je" (0F 84) to the "Unable to spawn class '%s' due to client/server context." log.
	// That blocks every server-only actor (AthenaAIDirector, AthenaNavMesh, ...). The 6-byte je is NOPed in LaunchWindows.
	inline constexpr uint64 SpawnActorClientContextJe     = 0x0FD9595;

	// ---- NetDriver (tick + listen). The GameMode area uses the listen natives in FortGameModeAthena.
	// UNetDriver::TickFlush, void(UNetDriver*, float DeltaSeconds): UIpNetDriver vtable 0xA938E78 slot 0x69 (shared by 4 driver vtables).
	// Called every frame by InternalTickFlush 0x1079944, which RegisterTickEvents 0x15B7A0C binds to UWorld::TickFlushEvent (World+0x4B0).
	// The client build compiled the ServerReplicateActors call out of it, so the hook runs the Tickers and Fracture's own replication first. 32.11: 0x23CE5C4
	inline constexpr uint64 TickFlush                     = 0x1071A84;
	// 32.11: 0x71152EC  void(APlayerController*). 23.10 calls the movement component directly: VFT::Engine::NetworkPrediction_SendClientAdjustment
	inline constexpr uint64 SendClientAdjustment          = 0x0;

	// ---- Replication (23.10 only). The client exe has no UNetDriver::ServerReplicateActors, and UFortReplicationGraph is gutted
	// (InitForNetDriver/InitializeActorsInWorld/AddClientConnection are "ret", so it never builds its class policies and crashed in
	// GetMappingPolicy on the first actor removal). NetDriver.cpp replicates with the same engine primitives the replay recorder
	// uses (FReplayHelper::ReplicateActor 0x9D73CB4 calls all of these).
	inline constexpr uint64 ActorChannel_ReplicateActor   = 0x9B7BE94; // int64(UActorChannel*). Caller must skip closing channels (UChannel+0x30 & 2), as FReplayHelper does
	inline constexpr uint64 ActorChannel_SetChannelActor  = 0x10B72A4; // void(UActorChannel*, AActor*, uint32 ESetChannelActorFlags = 0)
	inline constexpr uint64 Connection_CreateChannelByName = 0x0F61A34; // UChannel*(UNetConnection*, const FName& ChName, uint32 EChannelCreateFlags (2 = OpenedLocally), int32 ChIndex (-1 = first free))
	inline constexpr uint64 Connection_FindActorChannelRef = 0x9B88ED0; // UActorChannel*(UNetConnection*, const TWeakObjectPtr<AActor>&)
	inline constexpr uint64 Actor_CallPreReplication      = 0x9A60474; // void(AActor*, UNetDriver*): authority check, FindOrCreateRepChangedPropertyTracker 0x9CAD3D4, PreReplication (vtable 0x62)
	inline constexpr uint64 Actor_IsNetStartupActor       = 0x10B812C; // bool(const AActor*)
	// The 23.10 client exe has UWorld::Listen compiled out (LoadMap logs "failed to Listen" without calling anything),
	// so the GameNetDriver must be created by hand with these four (FortGameModeAthena SetupNetDriver).
	inline constexpr uint64 GetWorldContextFromWorld      = 0x0FD5938; // FWorldContext*(UEngine*, UWorld*): walks Engine+0xD50 WorldList, matches Context+0x2B8. Called by UEngine::CreateNamedNetDriver 0x15B9138. 32.11: 0x1973A84
	inline constexpr uint64 CreateNetDriver_Local         = 0x15B91E4; // UNetDriver*(UEngine*, FWorldContext&, FName NetDriverDefinition, FName NetDriverName): logs "CreateNamedNetDriver failed to create driver from definition %s"; called by CreateNamedNetDriver_Local 0x15B9188. 32.11: 0x2EF3758
	inline constexpr uint64 SetWorld                      = 0x15B7900; // void(UNetDriver*, UWorld*): UIpNetDriver vtable 0xA938E78 slot 123; writes World +0x150, WorldPackage +0x158, Notify +0x228 (= World+0x28). 32.11: 0x29664C8
	inline constexpr uint64 InitListen                    = 0x6A7A754; // bool(UIpNetDriver*, FNetworkNotify*, FURL&, bool bReuseAddressAndPort, FString& Error): vtable slot 90, calls InitBase (slot 88) then logs "%s IpNetDriver listening on port %i". 32.11: 0x734AB88
	// Removed (Iris, not in 23.10): UpdateIrisReplicationViews 32.11: 0x705EBE4, UReplicationSystem::PreSendUpdate 32.11: 0x63BF4A4

	// ---- GameStateBase
	inline constexpr uint64 GetServerWorldTimeSeconds     = 0x0; // 32.11: 0x1E35794  double(AGameStateBase*) (23.10 SDK: float). GetTimeSeconds 0x19C3A38 replaced by UGameplayStatics::GetTimeSeconds

	// ---- TimerManager
	inline constexpr uint64 GetWorldTimerManager          = 0x0; // 32.11: 0x16D2DC0  FTimerManager*(AActor*)
	inline constexpr uint64 FindTimer                     = 0x0; // 32.11: 0x16CF6F4  FTimerData*(FTimerManager*, FTimerHandle*)
	inline constexpr uint64 InternalClearTimer            = 0x0; // 32.11: 0x177914C  void(FTimerManager*, FTimerHandle)
	inline constexpr uint64 BindTimerDelegate             = 0x0; // 32.11: 0x9A2EE20  void(FTimerDelegate*, UObject*, void(*)(UObject*))
	inline constexpr uint64 MakeUnifiedTimerDelegate      = 0x0; // 32.11: 0x16D118C  FTimerUnifiedDelegate*(FTimerUnifiedDelegate*, FTimerDelegate*)
	inline constexpr uint64 InternalSetTimer              = 0x0; // 32.11: 0x16D1304  void(FTimerManager*, FTimerHandle*, FTimerUnifiedDelegate&&, float Rate, const FTimerManagerTimerParameters*)
	inline constexpr uint64 DestroyDelegate               = 0x0; // 32.11: 0x16E0B28  void(FDelegateBase*)

	// ---- ReplaySubsystem / FortGameModeZone
	inline constexpr uint64 UniqueNetIdRepl_ToString      = 0x0; // 32.11: 0x35E21FC  FString*(const FUniqueNetIdRepl*, FString*). Fallback: UFortKismetLibrary::GetDebugStringForUniqueId

	// ---- RecastNavMesh
	inline constexpr uint64 GetNewAreaID                  = 0x0; // 32.11: 0x76ED438  int32(ARecastNavMesh*, const UClass* AreaClass)

	// ---- FortEngine
	inline constexpr uint64 GetMaxTickRate                = 0x0; // 32.11: 0x189FE98  float(UEngine*, float DeltaTime, bool bAllowFrameRateSmoothing) -> 30
	inline constexpr uint64 CheckCheckpointHeartBeat      = 0x5AC7EF0; // 32.11: 0x521AFC0  uint32(FThreadHeartBeat*, double*) -> -1 = no hang. Logs "Failed to reach checkpoint within alotted time"; without this the server dies 600 s in (Fort.LoadingScreenHeartbeatHangDuration, the server never leaves the loading screen)
	inline constexpr uint64 FortEngineFloatGlobal         = 0x0; // 32.11: 0x130DCC64 float global, set to 0

	// ---- FortGameModeZone (voice chat)
	inline constexpr uint64 SendVoiceChatToken            = 0x0; // 32.11: 0x9A45C00  void(AFortGameModeZone*, AFortPlayerControllerZone*, int32 RequestID, bool, const FString& ChannelName)
	inline constexpr uint64 EvaluateVoiceChannelMutators  = 0x0; // 32.11: 0x917F200  bool(AFortGameModeAthena*, FString* OutChannel, AFortPlayerControllerZone*)
	inline constexpr uint64 EnableVoiceChannelMutatorUsage = 0x0; // 32.11: 0x12C5D6EC int32 global (CVar value)
	inline constexpr uint64 IOnlineSubsystem_Get          = 0x0; // 32.11: 0x21048AC  IOnlineSubsystem*(const FName&)
	inline constexpr uint64 GetMcpGameService             = 0x0; // 32.11: 0x1F60394  TSharedRef*(IOnlineSubsystem*, TSharedRef*)
	inline constexpr uint64 GetIdentityInterface          = 0x0; // 32.11: 0x2C7C0F0  TSharedRef*(IOnlineSubsystem*, TSharedRef*)
	inline constexpr uint64 McpProcessRequest             = 0x0; // 32.11: 0x762A4A0  void(IOnlineSubsystem*, McpGameService*, const FUniqueNetId*, const TSharedRef<IHttpRequest>*)
	inline constexpr uint64 TSharedRef_Destructor         = 0x0; // 32.11: 0x14EAAD8  void(FSharedRef*)
	inline constexpr uint64 McpSubsystemName              = 0x0; // 32.11: 0x12ED97E8 FName global ("MCP")
	inline constexpr uint64 TJsonReaderFactory_Create     = 0x0; // 32.11: 0x27DF56C  TSharedRef*(TSharedRef*, const FString*)
	inline constexpr uint64 FJsonSerializer_Deserialize   = 0x0; // 32.11: 0x22CB314  bool(TJsonReader*, TSharedPtr<FJsonObject>*, int32 Flags)
	inline constexpr uint64 TryGetStringField             = 0x0; // 32.11: 0x22C9958  bool(FJsonObject*, const FJsonKey*, FString*)
	// GetCurrentPlaylistData 32.11: 0x4B6DB14 -> GameState->CurrentPlaylistInfo.BasePlaylist; FScalableFloat::AsBool 32.11: 0x1EECCB4 -> FScalableFloat::Evaluate

	// ---- FortTeamInfo
	inline constexpr uint64 AddToTeam                     = 0x0; // 32.11: 0x9B939E4  bool(AFortTeamInfo*, AController*)

	// ---- McpProfileGroup
	inline constexpr uint64 SendRequestNow                = 0x1BBF8B0; // 23.10: logs "SendRequestNow Error: %s"; Context 1 = dedicated_server route -> "FATAL: ... without WITH_SERVER_CODE", 0/3 = normal route. 32.11: 0x7DE4ED0  void*(UMcpProfileGroup*, FMcpRequest*, int32 Context) -> Context forced to 3
}

namespace VFT::Engine
{
	// 23.10 replication (NetDriver.cpp). No ReplicationDriver is used: UReplicationGraph::ServerReplicateActors 0x6F45D1C only bumps
	// ReplicationFrame and returns 0, and its init slots are "ret" stubs in every graph vtable (0xABD5FC8/0xABD75B8/0xABD8930/0xAFC82A0).
	inline constexpr uint32 Actor_IsNetRelevantFor        = 0x9B; // bool(const AActor*, const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation). AActor impl 0x9A79BEC
	inline constexpr uint32 Channel_Close                 = 0x58; // int64(UChannel*, uint8 EChannelCloseReason): 3 = Relevancy, 4 = TearOff
	inline constexpr uint32 Connection_IsNetReady         = 0x62; // int32(UNetConnection*, bool bSaturate): QueuedBits (+0x200) + SendBuffer bits (+0x698) <= 0. Impl 0x9CA4540
	inline constexpr uint32 Connection_ClientHasInitializedLevelFor = 0x71; // bool(const UNetConnection*, const AActor*): client reported the actor's level visible. Impl 0x9C9F494
	// INetworkPredictionInterface vtable (0 dtor, 1 _getUObject): UCharacterMovementComponent::SendClientAdjustment 0x9B1865C, the only caller of
	// ServerSendMoveResponse 0x9B1D130 (sends the move acks/corrections). The interface sits at CMC+0x158. 32.11 used APlayerController::SendClientAdjustment.
	inline constexpr uint32 NetworkPrediction_SendClientAdjustment = 0x2;

	inline constexpr uint32 GameModeZone_SendVoiceChatChannelJoin = 0; // 32.11: 0x1B8  void(AFortGameModeZone*, AFortPlayerControllerZone*)
	inline constexpr uint32 IdentityInterface_GetUniquePlayerId   = 0; // 32.11: 0x22   TSharedPtr<const FUniqueNetId>*(IOnlineIdentity*, TSharedPtr*, int32 LocalUserNum)
	inline constexpr uint32 McpGameService_CreateRequest  = 0;    // 32.11: 0x1B   TSharedRef<IHttpRequest>*(Service*, TSharedRef*)
	inline constexpr uint32 McpGameService_GetBaseUrl     = 0;    // 32.11: 0xB    FString*(Service*, FString*)
	inline constexpr uint32 HttpRequest_GetStatus         = 0;    // 32.11: 0x2    EHttpRequestStatus(IHttpRequest*)
	inline constexpr uint32 HttpRequest_SetVerb           = 0;    // 32.11: 0xC    void(IHttpRequest*, const FString&)
	inline constexpr uint32 HttpRequest_SetURL            = 0;    // 32.11: 0xD    void(IHttpRequest*, const FString&)
	inline constexpr uint32 HttpRequest_SetContentAsString = 0;   // 32.11: 0x12   void(IHttpRequest*, const FString&)
	inline constexpr uint32 HttpRequest_SetHeader         = 0;    // 32.11: 0x16   void(IHttpRequest*, const FString&, const FString&)
	inline constexpr uint32 HttpRequest_GetResponse       = 0;    // 32.11: 0x24   TSharedPtr<IHttpResponse>*(IHttpRequest*, TSharedPtr*)
	inline constexpr uint32 HttpResponse_GetContentAsString = 0;  // 32.11: 0xC    FString*(IHttpResponse*, FString*)
}

namespace Member::Engine
{
	inline constexpr uint32 NetDriver_Flag811             = 0x0;  // 32.11: UNetDriver+0x811 bool set to true right after CreateNetDriver_Local (FortGameModeAthena). 0 = skip
	// Removed (Iris, not in 23.10): UNetDriver+0x808 UReplicationSystem*

	// 23.10 replication (NetDriver.cpp)
	inline constexpr uint32 NetDriver_ReplicationFrame    = 0x440; // uint32, "++NetDriver->ReplicationFrame" in UReplicationGraph::ServerReplicateActors 0x6F45D1C. Must change every frame or RepLayout stops comparing properties
	inline constexpr uint32 NetDriver_NetworkObjects      = 0x720; // FNetworkObjectList* (TSharedPtr object), read by UNetDriver::RemoveNetworkActor 0x10B7D0C
	inline constexpr uint32 NetworkObjectList_Active      = 0x50;  // TSet<TSharedPtr<FNetworkObjectInfo>> ActiveNetworkObjects (AllNetworkObjects at +0x0). Element stride 0x18, allocation bits inline +0x10 / heap +0x20
	inline constexpr uint32 NetworkObjectInfo_NextUpdateTime = 0x10; // double, compared with UWorld::TimeSeconds. UNetDriver::ForceNetUpdate 0x9CADBC8 writes TimeSeconds - 0.01 here
	inline constexpr uint32 World_TimeSeconds             = 0x678; // double UWorld::TimeSeconds (read by UNetDriver::ForceNetUpdate)
	inline constexpr uint32 Connection_State              = 0x134; // EConnectionState: 1 Closed, 2 Pending, 3 Open
	inline constexpr uint32 Channel_Flags                 = 0x30;  // UChannel bitfield byte: 0x2 = Closing (FReplayHelper::ReplicateActor tests it before ReplicateActor)
}
