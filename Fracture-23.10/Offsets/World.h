#pragma once

/*
* World: building actors, controller components, vehicles
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::World
{
	// ---- Building
	inline constexpr uint64 BroadcastNotifyBuildingNetCullDistChange = 0x0; // 32.11: 0x521A444  void(FMulticastDelegate*, ABuildingActor*, float CullDistance)
	inline constexpr uint64 BuildingNetCullDistChangeDelegate        = 0x0; // 32.11: 0x12C5E1F0 global multicast delegate the detour filters on
	inline constexpr uint64 SetCullDistanceOverride                  = 0x0; // 32.11: 0x7059998  void(AActor*, float CullDistanceSquared)
	inline constexpr uint64 ContainerSpawnLoot                       = 0x0; // 32.11: 0x94CCD48  bool ABuildingContainer::SpawnLoot(ABuildingContainer*)
	inline constexpr uint64 OnAuthorityRandomUpgradeApplied          = 0x0; // 32.11: 0x94C7DCC  void(ABuildingContainer*, FName& UpgradeTierGroup)
	inline constexpr uint64 SelectAndSetupMyBuildingLevel            = 0x0; // 32.11: 0x94EFF0C  bool(ABuildingFoundation*, void*)
	inline constexpr uint64 StreamInMyBuilding                       = 0x0; // 32.11: 0x94F3928  void(ABuildingFoundation*, bool)
	inline constexpr uint64 GetValidInteractionRequestController     = 0x0; // 32.11: 0x9A9E29C  AActor*(uint8* InteractionRequest)
	inline constexpr uint64 SMActorOnDamageServer                    = 0x8329FF0; // ABuildingActor::OnDamageServer, the UHT event thunk (FName 0xE997FDC) the damage handler ABuildingActor vtable slot 0x126 (0x8326B00, reached from ABuildingSMActor's 0x836A0FC "WeakPointHit") calls. 32.11: 0x94C7EE0  void(ABuildingSMActor*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&)
	inline constexpr uint64 SMActorOnDamageServerAlt                 = 0x1BDB45C; // the same thunk compiled a second time, called from ABuildingActor vtable slot 0x150 (0x1BDC754)
	inline constexpr uint64 SetIsDoorOpen                            = 0x0; // 32.11: 0x955C49C  void(ABuildingWall*, EDoorOpenStyle, TWeakObjectPtr<APawn>)

	// ---- Sentry
	inline constexpr uint64 SentryReturnToIdleCallA                  = 0x0; // 32.11: 0x94F6FD4  call site, rel32 at +3 redirected to ReturnToIdle
	inline constexpr uint64 SentryReturnToIdleCallB                  = 0x0; // 32.11: 0x94E8CA4  call site, rel32 at +3 redirected to ReturnToIdle
	inline constexpr uint64 SentryIdleRestartCall                    = 0x0; // 32.11: 0x5ACEECA  call site, rel32 at +3 redirected to IdleRestart
	inline constexpr uint64 SentryIdleRotationRenderGate             = 0x0; // 32.11: 0x12C5E30C uint8 global

	// ---- Reboot van (spawn machine)
	inline constexpr uint64 SetSpawnMachineState                     = 0x0; // 32.11: 0x951BC84  void(ABuildingGameplayActorSpawnMachine*, ESpawnMachineState)
	inline constexpr uint64 ResurrectNextPlayerCall                  = 0x0; // 32.11: 0x951ACF0  call site, rel32 at +3 redirected to ResurrectNextPlayer
	inline constexpr uint64 AddToAlivePlayers                        = 0x0; // 32.11: 0x91769C0  void(AFortGameModeAthena*, AFortPlayerControllerAthena*)
	inline constexpr uint64 SetResurrectingNow                       = 0x0; // 32.11: 0x943B638  void(UAthenaResurrectionComponent*, bool, bool)
	inline constexpr uint64 RemovePlayerIdForResurrection            = 0x0; // 32.11: 0x943A414  void(UAthenaResurrectionComponent*, const FUniqueNetIdRepl&)
	inline constexpr uint64 MulticastDelegateRemoveAll               = 0x0; // 32.11: 0x16E075C  void(FMulticastDelegate*, UObject*)
	inline constexpr uint64 EndSpectating                            = 0x0; // 32.11: 0x27DFD2C  void(AFortPlayerStateZone*)

	// ---- Upgrade bench
	inline constexpr uint64 IsWeaponInDataTable                      = 0x0; // 32.11: 0x9511C24  FWeaponUpgradeItemRow*(const UItemDefinitionBase*, EFortWeaponUpgradeDirection)
	inline constexpr uint64 GetUpgradeCost                           = 0x0; // 32.11: 0x950FA64  int32(const ABuildingItemWeaponUpgradeActor*, const EFortWeaponUpgradeCosts*)

	// ---- Controller / pawn components
	inline constexpr uint64 EnterAircraft                            = 0x844A2BC; // 23.10: UFortControllerComponent_Aircraft::EnterAircraft (logs "EnterAircraft: %s"), same as Native::FortniteAI::AircraftComponent_EnterAircraft. 32.11: 0x965F1E0  void(UFortControllerComponent_Aircraft*, AActor* Aircraft)
	inline constexpr uint64 InternalConvertPawn                      = 0x0; // 32.11: 0x96ECAB0  void*(UFortPawnComponent_Convert*, AFortPlayerPawnAthena*, UFortPawnComponent_Convert*)

	// ---- Vehicles
	inline constexpr uint64 VehiclePostInitializeComponents          = 0x0; // 32.11: 0x14E2328  void(AFortAthenaVehicle*)
	inline constexpr uint64 AbsorbDamageIntoDamagablePart            = 0x0; // 32.11: 0xB525578  void(AFortAthenaVehicle*, float&, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AFortPlayerPawn*)
	inline constexpr uint64 RepairAllDamageableParts                 = 0x0; // 32.11: 0x2BAF42C  void(AFortAthenaVehicle*, float)
	inline constexpr uint64 RefreshDamageablePartsInternal           = 0x0; // 32.11: 0x2BAF940  void(AFortAthenaVehicle*, const TArray<FVehicleDamageablePart>& Prev)
	inline constexpr uint64 GetVehicleBulletCollisionComponent       = 0x0; // 32.11: 0x5B9B1EC  UPrimitiveComponent*(AFortAthenaVehicle*)
	inline constexpr uint64 GetVehicleModConfig                      = 0x0; // 32.11: 0x9BCADB8  UFortVehicleModConfig*(IFortVehicleInterface*, const FGameplayTag*)
	inline constexpr uint64 VehicleModApplyToVehicleInternal         = 0x0; // 32.11: 0xA60996C  void(UFortVehicleModConfig*, IFortVehicleInterface*)
	inline constexpr uint64 VehicleModRemoveFromVehicleInternal      = 0x0; // 32.11: 0xA61B2A0  void(UFortVehicleModConfig*, IFortVehicleInterface*)
	inline constexpr uint64 ShouldSelfSpawnVehicle                   = 0x0; // 32.11: 0x9163780  bool(AFortAthenaVehicleSpawner*)
	inline constexpr uint64 EquipVehicleWeapon                       = 0x0; // 32.11: 0xA610714  void(UFortVehicleSeatWeaponComponent*, AFortPlayerPawn*, FWeaponSeatDefinition*, int32 ItemLevel)
}

namespace VFT::World
{
	inline constexpr uint32 BuildingContainer_BeginPlay              = 0;    // 32.11: 0x74   AActor::BeginPlay
	inline constexpr uint32 Sentry_Tick                              = 0;    // 32.11: 0xA0   AActor::Tick
	inline constexpr uint32 Sentry_BeginPlay                         = 0;    // 32.11: 0x74   AActor::BeginPlay
	inline constexpr uint32 Sentry_HandleDamaged                     = 0;    // 32.11: 0x139  ABuildingActor damage handler
	inline constexpr uint32 ItemCollector_FillVendingMachine         = 0;    // 32.11: 0x195
	inline constexpr uint32 WeaponUpgrade_GrantOutput                = 0;    // 32.11: 0x194  void(Bench, AFortPlayerControllerAthena*, const UFortItemDefinition*)
	inline constexpr uint32 Openable_Close                           = 0;    // 32.11: 0x1    IOpenableInterface vft, Close_Implementation(AController*)
	inline constexpr uint32 Openable_Open                            = 0;    // 32.11: 0x2    IOpenableInterface vft, Open_Implementation(AController*, bool)
	inline constexpr uint32 Interact_ServerOnAttemptInteract         = 0;    // 32.11: 0x15   IFortInteractInterface vft, bool(void*, uint8* Request)
	inline constexpr uint32 Interact_OnEndLongUse                    = 0;    // 32.11: 0x10   IFortInteractInterface vft, void(void*, AActor* Pawn, bool bUseCompleted)
	inline constexpr uint32 Interact_OnStartLongUse                  = 0;    // 32.11: 0x11   IFortInteractInterface vft, void(void*, AActor* Pawn)
	inline constexpr uint32 Vehicle_BreakDamageablePart              = 0;    // 32.11: 0x231  AFortAthenaVehicle, stubbed (ret) in the CDO
	inline constexpr uint32 Vehicle_RepairDamageablePart             = 0;    // 32.11: 0x232
	inline constexpr uint32 Vehicle_RepairAllDamageableParts         = 0;    // 32.11: 0x233
	inline constexpr uint32 Vehicle_AbsorbDamageIntoDamagablePart    = 0;    // 32.11: 0x23A
	inline constexpr uint32 VehicleInterface_CanApplyMod             = 0;    // 32.11: 0x39   IFortVehicleInterface vft, bool(void*, const FGameplayTag*)
	inline constexpr uint32 VehicleInterface_ApplyVehicleMod         = 0;    // 32.11: 0x3A   stubbed (ret)
	inline constexpr uint32 VehicleInterface_RemoveVehicleMod        = 0;    // 32.11: 0x3B   stubbed (ret)
	inline constexpr uint32 EffectContext_GetHitResult               = 0;    // 32.11: 0x19   FFortGameplayEffectContext vft, void(Ctx, AActor*, AActor*, FHitResult*, FVector*)
}

namespace Member::World
{
	inline constexpr uint32 Sentry_ReturnToIdleTimerHandle           = 0x0;  // 32.11: 0xC78  FTimerHandle
	inline constexpr uint32 Sentry_FixedRotationGoal                 = 0x0;  // 32.11: 0xBE0  FRotator (non-replicated copy)
	inline constexpr uint32 PlayerController_RespawnTimerHandle      = 0x0;  // 32.11: 0x3600 FTimerHandle on AFortPlayerControllerAthena
	inline constexpr uint32 GameMode_SpawnMachineDelegate            = 0x0;  // 32.11: 0x1428 multicast delegate the spawn machine unbinds from
	inline constexpr uint32 WeaponUpgrade_PendingEntry               = 0x0;  // 32.11: 0xD50  FFortItemEntry, followed by a bool (pending valid)
	inline constexpr uint32 ServerLongInteractInfo_StartTime         = 0x0;  // 32.11: 0x8    float inside FServerLongInteractInfo (23.10 SDK: Pad_8)
	inline constexpr uint32 WeaponSeatDefinition_WeaponItem          = 0x0;  // 32.11: 0x34   TWeakObjectPtr<UFortWorldItem> (23.10 SDK: inside Pad_31)
	inline constexpr uint32 WeaponSeatDefinition_Weapon              = 0x0;  // 32.11: 0x3C   TWeakObjectPtr<AFortWeapon>
	inline constexpr uint32 EffectContextHandle_Data                 = 0x0;  // 32.11: 0x8    FGameplayEffectContext* inside FGameplayEffectContextHandle
}
