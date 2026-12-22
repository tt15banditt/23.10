#pragma once

/*
* Player: controllers, pawns, movement, inventory, items, weapons, missions
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::Player
{
	// ---- Inventory / item entries (FortInventory.cpp); 0 = C++ fallback in FortInventory.cpp
	inline constexpr uint64 AssignItemEntry                  = 0x0; // 32.11: 0x1BC5450  FFortItemEntry* FFortItemEntry::operator=(FFortItemEntry*, const FFortItemEntry*)
	inline constexpr uint64 ConstructItemEntry               = 0x0; // 32.11: 0x1BC4DB4  FFortItemEntry* FFortItemEntry::FFortItemEntry(FFortItemEntry*)
	inline constexpr uint64 DestroyItemEntry                 = 0x0; // 32.11: 0x1BC5354  void FFortItemEntry::~FFortItemEntry(FFortItemEntry*)

	// ---- FortPlayerController.cpp
	inline constexpr uint64 CanAffordToPlaceBuildableClass   = 0x0; // 32.11: 0xA21CED8  bool(AFortPlayerController*, FBuildingClassData, bool)
	inline constexpr uint64 CantBuild                        = 0x0; // 32.11: 0x9A95ED4  int64(UWorld*, TSubclassOf<AActor>&, FVector, FRotator, bool, TArray<ABuildingSMActor*>*, char*)
	inline constexpr uint64 PayBuildableClassPlacementCost   = 0x0; // 32.11: 0xA24BD50  int32(AFortPlayerController*, FBuildingClassData)
	inline constexpr uint64 ReplaceBuildingActor             = 0x0; // 32.11: 0x9538A78  ABuildingSMActor*(ABuildingSMActor*, uint32, TSubclassOf<ABuildingSMActor>&, uint32, int32, bool, AFortPlayerController*)
	inline constexpr uint64 ConstructAbilitySpec             = 0x0; // 32.11: 0x7CF6DD0  void(FGameplayAbilitySpec*, const UObject* Ability, int Level, int InputID, UObject* SourceObject)
	inline constexpr uint64 GiveAbilityAndActivateOnce       = 0x0; // 32.11: 0x7CBA17C  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle*, FGameplayAbilitySpec*, const FGameplayEventData*)
	inline constexpr uint64 BotEquipBestWeapon               = 0xA0AE8F0; // AFortAthenaAIBotController::EquipBestWeapon (UFunction thunk 0xA0D70E0); 23.10 takes only the controller and returns the AFortWeapon*. 32.11: 0xA779BA0  void(AFortAthenaAIBotController*, bool)
	inline constexpr uint64 RemoveInventoryItem              = 0x0; // 32.11: 0xA251E20  bool AFortPlayerController::RemoveInventoryItem(IFortInventoryOwnerInterface*, FGuid&, int32, bool, bool)

	// ---- FortPlayerControllerAthena.cpp
	inline constexpr uint64 InitializePlayerGameplayAbilities= 0x86A7F28; // 32.11: 0x9A8894C  void(IFortAbilitySystemInterface*) (23.10: only caller of the "InitializePlayerGameplayAbilities with invalid PlayerStateOrProxy!" log helper; callers pass PlayerState+0x400)
	inline constexpr uint64 GetPlayerViewPoint               = 0x0; // 32.11: 0x1C9AC68  void(APlayerController*, FVector&, FRotator&)
	inline constexpr uint64 OnPawnDied                       = 0x0; // 32.11: 0x921754C  void(AFortPlayerControllerAthena*, AFortPawn*, float, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AActor*)
	inline constexpr uint64 StartRespawnTimerCall            = 0x0; // 32.11: 0x925B829  call site, rel32 at +1 patched to StartRespawnTimer
	inline constexpr uint64 StartRespawnTimer                = 0x0; // 32.11: 0x9228A2C  void(AFortPlayerControllerAthena*, float, bool)
	inline constexpr uint64 SetServerTimeForRespawn          = 0x0; // 32.11: 0x9228C1C  void(AFortPlayerControllerAthena*, float)
	inline constexpr uint64 GetTeamMembers                   = 0x0; // 32.11: 0x927AA08  TArray<TWeakObjectPtr<AFortPlayerStateAthena>>*(AFortPlayerStateAthena*)
	inline constexpr uint64 StartEndGamePhaseTeam            = 0x0; // 32.11: 0x918EFF4  bool(AFortGameModeAthena*, uint8, AFortPlayerStateAthena*, int32, APawn*, UFortWeaponItemDefinition*, EDeathCause)

	// ---- FortPlayerControllerZone.cpp
	inline constexpr uint64 ClientOnPawnDied                 = 0x0; // 32.11: 0xA2936BC  void(AFortPlayerControllerZone*, FFortPlayerDeathReport&)
	inline constexpr uint64 BeginSpectating                  = 0x0; // 32.11: 0xA2C9730  void(AFortPlayerStateZone*, AFortPlayerStateZone*)

	// ---- FortPickup.cpp / FortPickupAthena.cpp
	inline constexpr uint64 SetPickupItems                   = 0x0; // 32.11: 0x9CDB314  void(AFortPickup*, FFortItemEntry*, TArray<FFortItemEntry>*, uint8 SourceType, bool, uint8 SpawnSource)
	inline constexpr uint64 GivePickupTo                     = 0x881D13C; // AFortPickup vtable slot 0xDF, shared by every pickup class; the client build only marks and destroys the pickup (no inventory add). 32.11: 0x9CD6F20  void(AFortPickup*, IFortInventoryOwnerInterface*, bool bDestroyAfterPickup)
	inline constexpr uint64 FinishedTargetSpline             = 0x881891C; // the pickup's fly timer callback (bound in 0x1842DE0 from SetPickupTarget): resolves PickupLocationData.PickupTarget and calls GivePickupTo, else logs "pickup could NOT be given". void in 23.10. 32.11: 0x2878094  bool(AFortPickup*)
}

namespace VFT::Player
{
	// ---- UFortWorldItem (FortInventory.cpp / FortWorldItem.cpp)
	inline constexpr uint32 WorldItem_OnAddedToInventory     = 0x0;  // 32.11: 0xB2  bool(UFortWorldItem*, IFortInventoryOwnerInterface*)
	inline constexpr uint32 WorldItem_OnRemovedFromInventory = 0x0;  // 32.11: 0xB3  bool(UFortWorldItem*, IFortInventoryOwnerInterface*, uint32 Count)
	inline constexpr uint32 WorldItem_SetLoadedAmmo          = 0x0;  // 32.11: 0xC4  bool(UFortWorldItem*, int)
	inline constexpr uint32 WorldItem_SetPhantomReserveAmmo  = 0x0;  // 32.11: 0xC5  bool(UFortWorldItem*, unsigned int)

	// ---- IFortInventoryOwnerInterface (InventoryManagementLibrary.cpp)
	inline constexpr uint32 InventoryOwner_RemoveInventoryItem = 0x0; // 32.11: 0x3D  bool(IFortInventoryOwnerInterface*, FGuid&, int32, bool, bool)

	// ---- AFortPlayerControllerAthena (FortPlayerControllerAthena.cpp / FortPlayerControllerZone.cpp)
	inline constexpr uint32 PCAthena_RestoreZone0            = 0x0;  // 32.11: 0x12D  restored to AFortPlayerControllerZone's implementation
	inline constexpr uint32 PCAthena_RestoreZone1            = 0x0;  // 32.11: 0x28C  restored to AFortPlayerControllerZone's implementation
	inline constexpr uint32 PCAthena_RestorePC               = 0x0;  // 32.11: 0x283  restored to AFortPlayerController's implementation
	inline constexpr uint32 PC_AcknowledgePossession         = 0x0;  // 32.11: 0x135  void(APlayerController*, APawn*) called on the AFortPlayerController CDO vtable
	inline constexpr uint32 PCAthena_ServerSpectateActor     = 0x0;  // 32.11: 0x48C  void(AFortPlayerControllerAthena*, AActor*, bool)
	inline constexpr uint32 Controller_ChangeState           = 0x0;  // 32.11: 0xED   void(AController*, FName)
	inline constexpr uint32 Pawn_ApplyCosmeticLoadout        = 0x0;  // 32.11: 0x29E  void(APawn*, const FFortAthenaLoadout*, bool, UObject*)
}

namespace Member::Player
{
	inline constexpr uint32 TeamInfo_Place                   = 0x0;  // 32.11: 0x410  int32 placement on AFortTeamInfoAthena (0 = derived from teammates' Place)
	inline constexpr uint32 Pawn_LastEquippedItemGuid       = 0x0;  // 32.11: &AFortPawn::VehicleInputComponent - 0x20  FGuid last equipped item (no SDK field in 23.10)

	// UE 5.1 FFastArraySerializer fields hidden in SDK padding (engine layout, not a 32.11 offset)
	inline constexpr uint32 FastArray_IDCounter             = 0x50;
	inline constexpr uint32 FastArray_CachedNumItems        = 0xF8;
	inline constexpr uint32 FastArray_CachedNumItemsToConsiderForWriting = 0xFC;
}
