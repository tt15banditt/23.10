#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortPlayerPawnAthena.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortNonPlayerConversationParticipantComponent.h"
#include "FortniteGame/Source/FortniteGame/Public/Pawns/FortPlayerPawn.h"

INIT_POSTLOAD(AFortPlayerPawnAthena);

static void (*TriggerAbilityFromAnimationOG)(AFortPlayerPawnAthena*, UObject*, uint32, uint32, bool, uint32);
static bool (*ServerOnAttemptInteractOG)(void*, uint8*);

static int64 InteractInterfaceOffset = 0;

static AFortPlayerPawnAthena* GetInteractInterfacePawn(void* InteractInterface)
{
    return (AFortPlayerPawnAthena*)(__int64(InteractInterface) - InteractInterfaceOffset);
}

static void ForceReviveFromDBNO(UObject* Context, FFrame& Stack)
{
    AActor* EventInstigator;

    Stack.StepCompiledIn(&EventInstigator);
    Stack.IncrementCode();

    ReviveFromDBNO((AFortPlayerPawnAthena*)Context, EventInstigator, true);
}

static void ServerNotifyStartLongUse(void* InteractInterface, AFortPlayerPawnAthena* InteractingPawn)
{
    auto Pawn = GetInteractInterfacePawn(InteractInterface);

    if (Pawn->IsDBNO())
        UpdateDBNORevivingActors(Pawn);
}

static void ServerNotifyEndLongUse(void* InteractInterface, AFortPlayerPawnAthena* InteractingPawn, bool bUseCompleted)
{
    auto Pawn = GetInteractInterfacePawn(InteractInterface);

    if (Pawn->DBNORevivingActorsCount > 0)
        UpdateDBNORevivingActors(Pawn);
}

static void TriggerAbilityFromAnimation(AFortPlayerPawnAthena* Pawn, UObject* Animation, uint32 ApplicationTag, uint32 MontageSectionIfBlocked, bool bSetNextSectionIfBlocked, uint32 MontageSectionIfTargetInvalid)
{
    TriggerAbilityFromAnimationOG(Pawn, Animation, ApplicationTag, MontageSectionIfBlocked, bSetNextSectionIfBlocked, MontageSectionIfTargetInvalid);

    if constexpr (Member::Pawn::PlayMontageWaitTarget_TargetDataPolicy == 0 || VFT::Pawn::Ability_SimulateTargetDataOnServer == 0)
        return;

    if (!Animation || Pawn->Role != ENetRole::ROLE_Authority || Pawn->IsLocallyControlled() || Pawn->IsBotControlled())
        return;

    auto AbilitySystemComponent = Pawn->AbilitySystemComponent;
    UFortGameplayAbility* Ability = nullptr;

    for (int i = 0; AbilitySystemComponent && !Ability && i < AbilitySystemComponent->ActivatableAbilities.Items.Num(); i++)
    {
        auto& Spec = AbilitySystemComponent->ActivatableAbilities.Items[i];

        for (auto Instances : { &Spec.ReplicatedInstances, &Spec.NonReplicatedInstances })
        {
            for (auto Instance : *Instances)
            {
                if (!Ability && Instance && Instance->IsA(UFortGameplayAbility::StaticClass()) && Instance->CurrentMontage == Animation)
                    Ability = (UFortGameplayAbility*)Instance;
            }
        }
    }

    if (!Ability || Ability->NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::LocalPredicted)
        return;

    for (auto Task : Ability->ActiveTasks)
    {
        if (Task && Task->IsA(UFortAbilityTask_PlayMontageWaitTarget::StaticClass()) &&
            *(EFortAbilityTargetDataPolicy*)(uint64(Task) + Member::Pawn::PlayMontageWaitTarget_TargetDataPolicy) == EFortAbilityTargetDataPolicy::SimulateOnServer)
        {
            ((void (*)(UFortGameplayAbility*, UObject*, uint32))static_cast<UObject*>(Ability)->VTable[VFT::Pawn::Ability_SimulateTargetDataOnServer])(Ability, AbilitySystemComponent, ApplicationTag);
            return;
        }
    }
}

static void SetIsInsideSafeZone(AFortPlayerPawnAthena* Pawn, bool bNewValue)
{
    if (Pawn->bIsInsideSafeZone == bNewValue)
        return;

    Pawn->bIsInsideSafeZone = bNewValue;
    Pawn->OnRep_IsInsideSafeZone();
}

static void UpdateOutsideSafeZone(AFortPlayerPawnAthena* Pawn)
{
    SetIsInsideSafeZone(Pawn, !Pawn->bIsInAnyStorm);
}

static bool ServerOnAttemptInteract(void* InteractInterface, uint8* Request)
{
    auto Result = ServerOnAttemptInteractOG(InteractInterface, Request);

    if constexpr (VFT::Pawn::Interact_CanInteract == 0)
        return Result;

    if (Request[1] != 0 || Request[0] != 1 || !((bool (*)(void*, uint8*))(*(void***)InteractInterface)[VFT::Pawn::Interact_CanInteract])(InteractInterface, Request))
        return Result;

    static auto GetValidInteractionRequestController = NativeFn<AActor* (*)(uint8*)>(Native::Pawn::GetValidInteractionRequestController);
    static auto GetNPCConversationComponentForInteraction = NativeFn<bool (*)(AFortPlayerPawnAthena*, AActor*, UObject**)>(Native::Pawn::GetNPCConversationComponentForInteraction);
    static auto GetInteractionRequestController = NativeFn<AActor* (*)(uint8*)>(Native::Pawn::GetInteractionRequestController);

    if (!GetValidInteractionRequestController || !GetNPCConversationComponentForInteraction || !GetInteractionRequestController)
        return Result;

    auto Pawn = GetInteractInterfacePawn(InteractInterface);
    auto Controller = GetValidInteractionRequestController(Request);
    UObject* ConversationComponent = nullptr;

    if (!Controller || !GetNPCConversationComponentForInteraction(Pawn, Controller, &ConversationComponent) || !ConversationComponent)
        return Result;

    if (auto Instigator = GetInteractionRequestController(Request))
    {
        auto NPCConversationComponent = (UFortNonPlayerConversationParticipantComponent*)ConversationComponent;
        StartConversation(NPCConversationComponent, NPCConversationComponent->ConversationEntryTag, Instigator, Pawn);
    }

    return Result;
}

// 32.11 moved the pawn between Iris team replication groups. 23.10 has no Iris, team relevancy is native.
void UpdateTeamGroup(APawn* Pawn, APlayerState* OldPlayerState, APlayerState* NewPlayerState)
{
}

void AFortPlayerPawnAthena__PostLoad()
{
    auto PawnClass = AFortPlayerPawnAthena::StaticClass();
    auto DefaultPawn = AFortPlayerPawnAthena::GetDefaultObj();
    auto PawnVft = static_cast<UObject*>(DefaultPawn)->VTable;
    auto InteractInterface = DefaultPawn->GetInterface(IFortInteractInterface::StaticClass());
    auto InteractVft = InteractInterface ? *(void***)InteractInterface : nullptr;

    InteractInterfaceOffset = InteractInterface ? __int64(InteractInterface) - __int64(DefaultPawn) : 0;

    ExecHook(PawnClass->GetFunction(FName(L"ForceReviveFromDBNO")), ForceReviveFromDBNO);

    if (InteractVft)
    {
        VirtualSwap(InteractVft, VFT::Pawn::Interact_ServerNotifyEndLongUse, ServerNotifyEndLongUse);
        VirtualSwap(InteractVft, VFT::Pawn::Interact_ServerNotifyStartLongUse, ServerNotifyStartLongUse);

        if constexpr (VFT::Pawn::Interact_ServerOnAttemptInteract != 0)
            ServerOnAttemptInteractOG = decltype(ServerOnAttemptInteractOG)(InteractVft[VFT::Pawn::Interact_ServerOnAttemptInteract]);

        VirtualSwap(InteractVft, VFT::Pawn::Interact_ServerOnAttemptInteract, ServerOnAttemptInteract);
    }

    // VTable is ambiguous on AFortPlayerPawnAthena in the 23.10 SDK (interfaces), so swap on the UObject vtable directly
    if constexpr (VFT::Pawn::TriggerAbilityFromAnimation != 0)
        TriggerAbilityFromAnimationOG = decltype(TriggerAbilityFromAnimationOG)(PawnVft[VFT::Pawn::TriggerAbilityFromAnimation]);

    VirtualSwap(PawnVft, VFT::Pawn::TriggerAbilityFromAnimation, TriggerAbilityFromAnimation);
    VirtualSwap(PawnVft, VFT::Pawn::SetIsInsideSafeZone, SetIsInsideSafeZone);
    VirtualSwap(PawnVft, VFT::Pawn::UpdateOutsideSafeZone, UpdateOutsideSafeZone);
}
