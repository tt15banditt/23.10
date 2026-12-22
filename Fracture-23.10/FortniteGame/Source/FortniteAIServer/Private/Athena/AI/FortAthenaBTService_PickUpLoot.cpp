#include "pch.h"
#include "Shared.h"

INIT_MODULE(UFortAthenaBTService_PickUpLoot);

static void (*OnBecomeRelevantOG)(UFortAthenaBTService_PickUpLoot*, UBehaviorTreeComponent*, uint8*);

static uint8 OnPickupInteractionExecutionStatusChanged(UFortAthenaBTService_PickUpLoot* Service, UBlackboardComponent* Blackboard, uint16, UBehaviorTreeComponent* OwnerComp)
{
    static auto ConstructInteractionType = NativeFn<FInteractionType* (*)(FInteractionType*, AFortPlayerPawn*, ETInteractionType)>(Native::FortniteAI::InteractionType_Construct);
    static auto FlyToPlayer = NativeFn<void (*)(AFortPickup*, AFortPlayerPawn*)>(Native::FortniteAI::Pickup_FlyToPlayer);

    auto Controller = OwnerComp ? (AFortAthenaAIBotController*)OwnerComp->AIOwner : nullptr;

    if (!Controller || !Controller->IsA(AFortAthenaAIBotController::StaticClass()))
        return 0;

    auto Pawn = Controller->PlayerBotPawn;

    if (Blackboard->GetValueAsEnum(Service->InteractionExecutionStatusName) != 2 || !Pawn)
        return 1;

    auto Loot = (AActor*)Blackboard->GetValueAsObject(Service->LootObjectKeyName);

    if (!Loot || !Loot->IsA(AActor::StaticClass()))
        return 1;

    if (Loot->IsA(ABuildingActor::StaticClass()))
    {
        auto InteractInterface = Loot->GetInterface(IFortInteractInterface::StaticClass());

        if (!InteractInterface || !ConstructInteractionType)
            return 1;

        FInteractionType InteractionType;
        ConstructInteractionType(&InteractionType, Pawn, ETInteractionType::IT_LongPress);

        if constexpr (VFT::FortniteAI::InteractInterface_ServerInteract != 0)
            ((bool (*)(void*, FInteractionType*))(*(void***)InteractInterface)[VFT::FortniteAI::InteractInterface_ServerInteract])(InteractInterface, &InteractionType);
    }
    else if (Loot->IsA(AFortPickup::StaticClass()) && FlyToPlayer)
        FlyToPlayer((AFortPickup*)Loot, Pawn);

    return 1;
}

static void OnBecomeRelevant(UFortAthenaBTService_PickUpLoot* Service, UBehaviorTreeComponent* OwnerComp, uint8* NodeMemory)
{
    static auto CreateObserverDelegate = NativeFn<void* (*)(void*, UFortAthenaBTService_PickUpLoot*, void*, UBehaviorTreeComponent**)>(Native::FortniteAI::PickUpLoot_CreateObserverDelegate);
    static auto RegisterObserver = NativeFn<void* (*)(UBlackboardComponent*, uint64*, uint16, UObject*, void*)>(Native::FortniteAI::Blackboard_RegisterObserver);

    OnBecomeRelevantOG(Service, OwnerComp, NodeMemory);

    auto Blackboard = OwnerComp->BlackboardComp;

    if (!Blackboard || !CreateObserverDelegate || !RegisterObserver)
        return;

    if constexpr (Member::FortniteAI::PickUpLoot_InteractionStatusKeyId != 0)
    {
        struct alignas(16) { void* Function; uint64 Adjustment; } ObserverMethod{ (void*)OnPickupInteractionExecutionStatusChanged, 0 };
        uint8 ObserverDelegate[0x10];
        uint64 ObserverHandle = 0;

        RegisterObserver(Blackboard, &ObserverHandle, *(uint16*)(uint64(Service) + Member::FortniteAI::PickUpLoot_InteractionStatusKeyId), Service,
                         CreateObserverDelegate(ObserverDelegate, Service, &ObserverMethod, &OwnerComp));
    }
}

void UFortAthenaBTService_PickUpLoot__Init()
{
    Hook<UFortAthenaBTService_PickUpLoot>(VFT::FortniteAI::PickUpLoot_OnBecomeRelevant, OnBecomeRelevant, OnBecomeRelevantOG);
}
