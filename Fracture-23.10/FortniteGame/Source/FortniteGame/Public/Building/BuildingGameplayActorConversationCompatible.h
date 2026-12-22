#pragma once
#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortNonPlayerConversationParticipantComponent.h"

template <class T>
static bool (*ServerOnAttemptInteractOG)(void*, uint8*) = nullptr;

template <class T>
static int64 InteractInterfaceOffset = 0;

template <class T>
static bool ServerOnAttemptInteract(void* InteractInterface, uint8* Request)
{
    static auto GetValidInteractionRequestController = NativeFn<AActor* (*)(uint8*)>(Native::World::GetValidInteractionRequestController);

    auto Result = ServerOnAttemptInteractOG<T>(InteractInterface, Request);

    if (!Result || Request[0] != 1 || !GetValidInteractionRequestController)
        return Result;

    auto Controller = GetValidInteractionRequestController(Request);

    if (!Controller)
        return Result;

    auto Actor = (AActor*)(__int64(InteractInterface) - InteractInterfaceOffset<T>);
    auto Component = (UFortNonPlayerConversationParticipantComponent*)Actor->GetComponentByClass(UFortNonPlayerConversationParticipantComponent::StaticClass());

    if (Component && CanStartConversationWith(Component, Controller))
        StartConversation(Component, Component->ConversationEntryTag, Controller, Actor, std::is_same_v<T, ABuildingProp_ConversationCompatible> ? UFortPropConversationInstance::StaticClass() : nullptr);

    return Result;
}

template <class T>
static void HookServerOnAttemptInteract()
{
    if constexpr (VFT::World::Interact_ServerOnAttemptInteract == 0)
    {
        printf("[Fracture] %s ServerOnAttemptInteract skipped (23.10 vtable index not set in Offsets/)\n", T::StaticName().ToString().c_str());
        return;
    }

    auto DefaultObject = T::GetDefaultObj();
    auto InteractInterface = DefaultObject ? DefaultObject->GetInterface(IFortInteractInterface::StaticClass()) : nullptr;

    if (!InteractInterface)
        return;

    auto InteractVft = *(void***)InteractInterface;

    InteractInterfaceOffset<T> = __int64(InteractInterface) - __int64(DefaultObject);
    ServerOnAttemptInteractOG<T> = decltype(ServerOnAttemptInteractOG<T>)(InteractVft[VFT::World::Interact_ServerOnAttemptInteract]);
    VirtualSwap(InteractVft, VFT::World::Interact_ServerOnAttemptInteract, ServerOnAttemptInteract<T>);
}
