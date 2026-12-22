#pragma once

/*
* Pawn: FortPawn, FortPlayerPawn, FortPlayerPawnAthena, FortPhysicsPawn, movement, weapons
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::Pawn
{
	// ---- FortPawn
	inline constexpr uint64 OnDamageServerAlt                      = 0x250840C; // the same thunk compiled a second time (called from AFortPawn vtable slot 0x1DA 0x17D33B4 and 0x804364C)
	inline constexpr uint64 OnDamageServer                         = 0x8AA7F00; // AFortPawn::OnDamageServer, the UHT event thunk (FName 0xE9B8D44) called from AFortPawn vtable slot 0x187 (0x8AA0F20). 32.11: 0xA150DFC  void(AFortPawn*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&)

	// ---- FortPlayerPawn
	inline constexpr uint64 SetPickupTarget                        = 0x8821254; // AFortPickup vtable slot 0xDD (BlueprintSetPickupTarget's thunk 0x8827658 calls [vt+0x6E8]); starts the fly timer (0x1842DE0) that calls 0x881891C. 32.11: 0x9CDB4C8  void(AFortPickupAthena*, AFortPlayerPawnAthena*, float FlyTime, FVector& Direction, bool bPlayPickupSound)
	inline constexpr uint64 UpdateDBNOInteractCollision            = 0x0; // 32.11: 0x3215E94  void(AFortPlayerPawnAthena*)
	inline constexpr uint64 ConstructAbilitySpec                   = 0x0; // 32.11: 0x7CF6DD0  void(FGameplayAbilitySpec*, const UObject* AbilityCDO, int Level, int InputID, UObject* SourceObject)
	inline constexpr uint64 GiveAbilityAndActivateOnce             = 0x0; // 32.11: 0x7CBA17C  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle*, FGameplayAbilitySpec*, void* TriggerEventData)

	// ---- FortPlayerPawnAthena (interaction / NPC conversation)
	inline constexpr uint64 GetValidInteractionRequestController   = 0x0; // 32.11: 0x9A9E29C  AActor*(uint8* Request)
	inline constexpr uint64 GetNPCConversationComponentForInteraction = 0x0; // 32.11: 0xA17C574  bool(AFortPlayerPawnAthena*, AActor* Controller, UObject** OutComponent)
	inline constexpr uint64 GetInteractionRequestController        = 0x0; // 32.11: 0x9A9C3AC  AActor*(uint8* Request)

	// ---- FortWeapon
	inline constexpr uint64 K2_OnUnEquip                           = 0x0; // 32.11: 0xA684F84  void(AFortWeapon*)

	// ---- FortDecoTool
	inline constexpr uint64 CanAffordToPlaceBuildableClass         = 0x0; // 32.11: 0xA21CED8  bool(AFortPlayerControllerAthena*, FBuildingClassData)
	inline constexpr uint64 CantBuild                              = 0x0; // 32.11: 0x9A95ED4  __int64(UWorld*, TSubclassOf<ABuildingActor>&, FVector, FRotator, bool bMirrored, TArray<ABuildingSMActor*>* OutRemove, char* OutReason)
	inline constexpr uint64 PayBuildableClassPlacementCost         = 0x0; // 32.11: 0xA24BD50  int(AFortPlayerControllerAthena*, FBuildingClassData)

	// ---- FortOctopusTowhookAttachableProjectile
	inline constexpr uint64 CanGrappleToComponent                  = 0x0; // 32.11: 0x91CD05C  bool(AFortOctopusVehicle*, UActorComponent*)
}

namespace VFT::Pawn
{
	// ---- AFortPlayerPawnAthena
	inline constexpr uint32 SetDBNO                                = 0; // 32.11: 0x199  void(AFortPlayerPawnAthena*, bool) (called with false on revive; fallback sets bIsDBNO + OnRep_IsDBNO)
	inline constexpr uint32 TriggerAbilityFromAnimation            = 0; // 32.11: 0x1F9  void(Pawn, UObject* Animation, uint32 ApplicationTag, uint32, bool, uint32)
	inline constexpr uint32 ServerReviveFromDBNO_Implementation    = 0; // 32.11: 0x23A  void(Pawn, AController*)
	inline constexpr uint32 SetIsInsideSafeZone                    = 0; // 32.11: 0x271  void(Pawn, bool)
	inline constexpr uint32 UpdateOutsideSafeZone                  = 0; // 32.11: 0x272  void(Pawn)
	inline constexpr uint32 CanBeHoistedFromDBNO                   = 0; // 32.11: 0x2B9  bool(Hoistee, AController* Hoister) (fallback: IsDBNO and not already carried)

	// ---- IFortInteractInterface on AFortPlayerPawnAthena (interface vtable)
	inline constexpr uint32 Interact_ServerNotifyEndLongUse        = 0; // 32.11: 0x10  void(Interface*, AFortPlayerPawnAthena*, bool bUseCompleted)
	inline constexpr uint32 Interact_ServerNotifyStartLongUse      = 0; // 32.11: 0x11  void(Interface*, AFortPlayerPawnAthena*)
	inline constexpr uint32 Interact_ServerOnAttemptInteract       = 0; // 32.11: 0x15  bool(Interface*, uint8* Request)
	inline constexpr uint32 Interact_CanInteract                   = 0; // 32.11: 0x06  bool(Interface*, uint8* Request) (called inside ServerOnAttemptInteract)

	// ---- UFortGameplayAbility
	inline constexpr uint32 Ability_SimulateTargetDataOnServer     = 0; // 32.11: 0xAA  void(UFortGameplayAbility*, UAbilitySystemComponent*, uint32 ApplicationTag)

	// ---- AFortDecoTool
	inline constexpr uint32 DecoTool_SpawnDeco                     = 0; // 32.11: 0x198  ABuildingSMActor*(DecoTool, TSubclassOf<ABuildingSMActor>&, FVector&, FRotator&, ABuildingSMActor* Attached, EBuildingAttachmentType, int)
	inline constexpr uint32 DecoTool_ShouldAllowServerSpawnDeco    = 0; // 32.11: 0x1A3  bool(DecoTool, FVector&, FRotator&, ABuildingSMActor*, EBuildingAttachmentType)

	// ---- AFortOctopusTowhookAttachableProjectile
	inline constexpr uint32 OnRep_ReplicatedAttachedInfo           = 0; // 32.11: 0x103  void(AFortOctopusTowhookAttachableProjectile*)
}

namespace Member::Pawn
{
	inline constexpr uint32 EffectContextHandle_Data               = 0x8; // FGameplayEffectContextHandle::Data (TSharedPtr after the vtable). Engine layout, handle is 0x18 in both 32.11 and 23.10
	inline constexpr uint32 PlayMontageWaitTarget_TargetDataPolicy = 0x0; // 32.11: 0x100  EFortAbilityTargetDataPolicy in UFortAbilityTask_PlayMontageWaitTarget (not a UPROPERTY)
}
