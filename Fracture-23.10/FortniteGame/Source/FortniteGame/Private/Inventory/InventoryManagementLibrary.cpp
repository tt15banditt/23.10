#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_MODULE(UInventoryManagementLibrary);

static AFortInventory* GetOwnerInventory(UObject* Owner)
{
    if (Owner->IsA(AFortPlayerController::StaticClass()))
        return ((AFortPlayerController*)Owner)->WorldInventory;

    if (Owner->IsA(AFortAthenaAIBotController::StaticClass()))
        return ((AFortAthenaAIBotController*)Owner)->Inventory;

    return nullptr;
}

static void RemoveItem(UObject* Context, FFrame& Stack, bool* Ret)
{
    FScriptInterface InventoryOwner{};
    FGuid ItemGuid{};
    int32 Count = 0;
    Stack.StepCompiledIn(&InventoryOwner);
    Stack.StepCompiledIn(&ItemGuid);
    Stack.StepCompiledIn(&Count);
    Stack.IncrementCode();

    // 23.10 RemoveItem has no bForceRemoval / bForcePersistWhenEmpty parameters
    auto Owner = InventoryOwner.ObjectPointer;
    auto Interface = InventoryOwner.InterfacePointer;
    *Ret = Owner && Interface && Owner->GetInterface(IFortInventoryOwnerInterface::StaticClass());

    if (!*Ret || !Owner->IsA(AActor::StaticClass()) || ((AActor*)Owner)->Role != ENetRole::ROLE_Authority)
        return;

    if constexpr (VFT::Player::InventoryOwner_RemoveInventoryItem != 0)
    {
        auto OwnerRemoveInventoryItem = (bool (*)(void*, FGuid&, int32, bool, bool))(*(void***)Interface)[VFT::Player::InventoryOwner_RemoveInventoryItem];
        OwnerRemoveInventoryItem(Interface, ItemGuid, Count, false, false);
        return;
    }

    if (auto Inventory = GetOwnerInventory(Owner))
        RemoveInventoryItem(Inventory, ItemGuid, Count, false, false);
}

void UInventoryManagementLibrary__Init()
{
    ExecHook(FindFunction(UInventoryManagementLibrary::StaticClass(), "RemoveItem"), RemoveItem);
}
