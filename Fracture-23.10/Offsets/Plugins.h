#pragma once

/*
* Plugins: conversation, gameplay abilities, LivingWorld, VictoryCrowns, SpecialEvent, misc
* 0 = not found for 23.10 yet (hook skipped, native call guarded). Comment = 32.11 (Remix) value.
*/

namespace Native::Plugins
{
	// ---- CommonConversationRuntime (all three have SDK/GObjects fallbacks when 0)
	inline constexpr uint64 ConversationRegistry_TryGetRuntimeNodeFromGUID       = 0x0; // 32.11: 0x8A005B0  UConversationNode*(UConversationRegistry*, const FGuid*, UConversationDatabase*)
	inline constexpr uint64 ConversationTaskNode_CheckRequirements               = 0x0; // 32.11: 0x89FD158  EConversationRequirementResult(UConversationTaskNode*, const FConversationContext*)
	inline constexpr uint64 ConversationTaskNode_GenerateChoicesForDestinations  = 0x0; // 32.11: 0x89FEB04  void(TArray<FConversationBranchPoint>*, const FConversationContext*, const TArray<FGuid>*)

	// ---- GameplayAbilities
	inline constexpr uint64 AbilitySystemComponent_InternalTryActivateAbility    = 0x66CE0B4; // 32.11: 0x7CBB438 (23.10: only caller of the four "InternalTryActivateAbility called ..." log helpers)  bool(UAbilitySystemComponent*, FGameplayAbilitySpecHandle, FPredictionKey, UGameplayAbility**, void* OnEnded, const FGameplayEventData*)

	// ---- LagerRuntime
	inline constexpr uint64 LivingWorldManager_EnablePointProvider               = 0x0; // 32.11: 0xB4BA5E4  void(UFortAthenaLivingWorldManager*, const UObject* PointProvider)
	inline constexpr uint64 LivingWorldManager_DisablePointProvider              = 0x0; // 32.11: 0xB4B9FB4  void(UFortAthenaLivingWorldManager*, const UObject* PointProvider)
	inline constexpr uint64 LivingWorldPointProvider_RegisterToLivingWorldManager = 0x0; // 32.11: 0xB4E282C  void(IFortAthenaLivingWorldPointProviderInterface*, UObject* PointProvider)
}

namespace VFT::Plugins
{
	// ---- GameplayAbilities
	inline constexpr uint32 AbilitySystemComponent_InternalServerTryActivateAbility = 0x112; // 32.11: 0x11D (23.10: ServerTryActivateAbility_Implementation 0x66D6E6C calls [vt+0x890]; the slot is a ret stub in the client build)  void(UAbilitySystemComponent*, FGameplayAbilitySpecHandle, bool InputPressed, const FPredictionKey*, const FGameplayEventData*)
	inline constexpr uint32 AbilitySystemComponent_HandleGameplayEvent              = 0; // 32.11: 0xE3   int32(UAbilitySystemComponent*, FGameplayTag, const FGameplayEventData*) (UFortAbilitySystemComponentAthena CDO)

	// ---- CommonConversationRuntime
	inline constexpr uint32 ConversationInstance_OnConversationStarted         = 0; // 32.11: 0x59  void(UConversationInstance*)
	inline constexpr uint32 ConversationInstance_OnConversationEnded           = 0; // 32.11: 0x5A  void(UConversationInstance*)
	inline constexpr uint32 ConversationChoiceNode_NotifyChoicePickedByUser    = 0; // 32.11: 0x5E  void(UConversationChoiceNode*, const FConversationContext*, const FClientConversationOptionEntry*)
	inline constexpr uint32 ConversationTaskNode_GatherStaticExtraData         = 0; // 32.11: 0x5D  void(UConversationTaskNode*, const FConversationContext*, TArray<FConversationNodeParameterPair>*) (_Implementation)
	inline constexpr uint32 ConversationTaskNode_GenerateNextChoices           = 0; // 32.11: 0x62  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*)
	inline constexpr uint32 ConversationTaskNode_GatherChoices                 = 0; // 32.11: 0x63  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*) (UConversationLinkNode overrides it)
	inline constexpr uint32 ConversationTaskNode_GatherDynamicChoices          = 0; // 32.11: 0x65  void(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*) (UFortConversationTaskNode_SellItem)
	inline constexpr uint32 FortConversationTaskNode_CanPreviewChoice          = 0; // 32.11: 0x68  bool(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*)
	inline constexpr uint32 FortConversationTaskNode_GatherPreviewExtraData    = 0; // 32.11: 0x69  void(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*, TArray<FConversationNodeParameterPair>*)

	// ---- LagerRuntime
	inline constexpr uint32 LivingWorldManager_OnRegister                      = 0; // 32.11: 0x68  void(UFortAthenaLivingWorldManager*) (UActorComponent::OnRegister)
	inline constexpr uint32 LivingWorldManager_TickComponent                   = 0; // 32.11: 0x7B  void(UFortAthenaLivingWorldManager*, float, ELevelTick, FActorComponentTickFunction*)
	inline constexpr uint32 LivingWorldPointProvider_EnablePointProvider       = 0; // 32.11: 0xB   void(IFortAthenaLivingWorldPointProviderInterface*) (interface vtable)
	inline constexpr uint32 LivingWorldPointProvider_DisablePointProvider      = 0; // 32.11: 0xC   void(IFortAthenaLivingWorldPointProviderInterface*) (interface vtable)

	// ---- FortniteUI
	inline constexpr uint32 Actor_BeginPlay                                    = 0; // 32.11: 0x74  void(AActor*) (AFortTeamMemberPedestal gets AActor's)
}

namespace Member::Plugins
{
	/*
	* UConversationInstance private state (no UPROPERTY). 23.10 has no ActiveConversationGraph and FConversationBranchPoint
	* is 0x80 (FText 0x18), which fits the SDK class size 0x1A8 with the "likely" values. While these are 0 the state is
	* kept in a side table instead (engine natives that read the instance then see empty state).
	*/
	inline constexpr uint32 ConversationInstance_CurrentUserChoices         = 0x0; // 32.11: 0x40   TArray<FClientConversationOptionEntry> (likely 0x40)
	inline constexpr uint32 ConversationInstance_StartingEntryGameplayTag   = 0x0; // 32.11: 0x68   FGameplayTag                           (likely 0x60)
	inline constexpr uint32 ConversationInstance_StartingBranchPoint        = 0x0; // 32.11: 0x70   FConversationBranchPoint               (likely 0x68)
	inline constexpr uint32 ConversationInstance_CurrentBranchPoint         = 0x0; // 32.11: 0xE8   FConversationBranchPoint               (likely 0xE8)
	inline constexpr uint32 ConversationInstance_ClientBranchPoints         = 0x0; // 32.11: 0x160  TArray<FCheckpoint>                    (likely 0x168)
	inline constexpr uint32 ConversationInstance_CurrentBranchPoints        = 0x0; // 32.11: 0x170  TArray<FConversationBranchPoint>       (likely 0x178)
	inline constexpr uint32 ConversationInstance_ScopeStack                 = 0x0; // 32.11: 0x180  TArray<FConversationChoiceReference>   (likely 0x188)
	inline constexpr uint32 ConversationInstance_ConversationRNG            = 0x0; // 32.11: 0x190  FRandomStream                          (likely 0x198)
	inline constexpr uint32 ConversationInstance_bConversationStarted       = 0x0; // 32.11: 0x198  bool                                   (likely 0x1A0)

	// UConversationRegistry (falls back to scanning every loaded UConversationDatabase when 0)
	inline constexpr uint32 ConversationRegistry_EntryTagToEntryList        = 0x0; // 32.11: 0x150  TMap<FGameplayTag, TArray<FGuid>>

	// FMinimalGameplayCueReplicationProxy (size 0x2D0 and Owner 0x2C0 match 32.11, so the 32.11 values are likely unchanged)
	inline constexpr uint32 MinimalCueProxy_LastSourceArrayReplicationKey  = 0x0; // 32.11: 0x2C8  int32
	inline constexpr uint32 MinimalCueProxy_ReplicatedTagsInline           = 0x0; // 32.11: 0x40   TArray<FGameplayTag, TInlineAllocator<16>> inline storage
	inline constexpr uint32 MinimalCueProxy_ReplicatedTagsNum              = 0x0; // 32.11: 0x88   ArrayNum (heap pointer at -8, ArrayMax at +4)
	inline constexpr uint32 MinimalCueProxy_ReplicatedLocationsInline      = 0x0; // 32.11: 0x90   TArray<FVector_NetQuantize, TInlineAllocator<16>> inline storage
	inline constexpr uint32 MinimalCueProxy_ReplicatedLocationsNum         = 0x0; // 32.11: 0x218  ArrayNum (heap pointer at -8, ArrayMax at +4)
}
