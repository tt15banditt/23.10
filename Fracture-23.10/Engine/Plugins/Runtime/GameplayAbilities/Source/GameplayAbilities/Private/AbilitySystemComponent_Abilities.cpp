#include "pch.h"
#include "Shared.h"

INIT_MODULE(UAbilitySystemComponent);

/* 23.10 SDK has no FFastArraySerializer::MarkItemDirty; bumping the item and array keys is enough for an existing spec. */
static void MarkItemDirty(FGameplayAbilitySpecContainer& Container, FGameplayAbilitySpec& Spec)
{
    Spec.ReplicationKey++;

    if (++Container.ArrayReplicationKey == -1)
        Container.ArrayReplicationKey++;
}

static void InternalServerTryActivateAbility(UAbilitySystemComponent* AbilitySystemComponent, FGameplayAbilitySpecHandle Handle, bool InputPressed, FPredictionKey* PredictionKey, void* TriggerEventData)
{
    static auto InternalTryActivateAbility = NativeFn<bool (*)(UAbilitySystemComponent*, FGameplayAbilitySpecHandle, FPredictionKey, UGameplayAbility**, void*, void*)>(Native::Plugins::AbilitySystemComponent_InternalTryActivateAbility);

    FGameplayAbilitySpec* Spec = nullptr;

    for (auto& Item : AbilitySystemComponent->ActivatableAbilities.Items)
    {
        if (Item.Handle.Handle == Handle.Handle)
        {
            Spec = &Item;
            break;
        }
    }

    if (!Spec)
        return AbilitySystemComponent->ClientActivateAbilityFailed(Handle, PredictionKey->Current);

    Spec->InputPressed = true;

    UGameplayAbility* InstancedAbility = nullptr;

    // Without the native, TryActivateAbility (BlueprintCallable) activates with a server prediction key instead of the client's.
    auto bActivated = InternalTryActivateAbility ? InternalTryActivateAbility(AbilitySystemComponent, Handle, *PredictionKey, &InstancedAbility, nullptr, TriggerEventData) : AbilitySystemComponent->TryActivateAbility(Handle, true);

    if (!bActivated)
    {
        AbilitySystemComponent->ClientActivateAbilityFailed(Handle, PredictionKey->Current);
        Spec->InputPressed = false;
        MarkItemDirty(AbilitySystemComponent->ActivatableAbilities, *Spec);
    }
}

void UAbilitySystemComponent__Init()
{
    HookEvery<UAbilitySystemComponent>(VFT::Plugins::AbilitySystemComponent_InternalServerTryActivateAbility, InternalServerTryActivateAbility);
}
