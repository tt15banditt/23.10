#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Building/BuildingItemWeaponUpgradeActor.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_MODULE(ABuildingItemWeaponUpgradeActor);

static bool IsSameGuid(const FGuid& A, const FGuid& B)
{
    return A.A == B.A && A.B == B.B && A.C == B.C && A.D == B.D;
}

void ConsumeResource(AFortPlayerControllerAthena* PlayerController, const UFortItemDefinition* ResourceDefinition, int32 Amount)
{
    auto Inventory = PlayerController ? PlayerController->WorldInventory : nullptr;

    if (!Inventory || !ResourceDefinition || Amount <= 0)
        return;

    std::vector<std::pair<FGuid, int32>> Stacks;

    for (auto& Entry : Inventory->Inventory.ReplicatedEntries)
    {
        if (Entry.ItemDefinition == ResourceDefinition && Entry.Count > 0)
            Stacks.push_back({ Entry.ItemGuid, Entry.Count });
    }

    for (auto& [ItemGuid, Count] : Stacks)
    {
        if (Amount <= 0)
            break;

        auto Taken = Count < Amount ? Count : Amount;
        RemoveInventoryItem(Inventory, ItemGuid, Taken, false, false);
        Amount -= Taken;
    }
}

static void GrantOutput(ABuildingItemWeaponUpgradeActor* Bench, AFortPlayerControllerAthena* PlayerController, const UFortItemDefinition* UpgradedWeaponDefinition)
{
    static auto IsWeaponInDataTable = NativeFn<FWeaponUpgradeItemRow* (*)(const UFortItemDefinition*, EFortWeaponUpgradeDirection)>(Native::World::IsWeaponInDataTable);
    static auto GetUpgradeCost = NativeFn<int32 (*)(const ABuildingItemWeaponUpgradeActor*, const EFortWeaponUpgradeCosts*)>(Native::World::GetUpgradeCost);

    if constexpr (Member::World::WeaponUpgrade_PendingEntry == 0)
        return;

    if (!IsWeaponInDataTable || !GetUpgradeCost || !Bench || !PlayerController || !UpgradedWeaponDefinition || !PlayerController->WorldInventory)
        return;

    auto& PendingEntry = *(FFortItemEntry*)(__int64(Bench) + Member::World::WeaponUpgrade_PendingEntry);

    if (!*(bool*)(__int64(Bench) + Member::World::WeaponUpgrade_PendingEntry + sizeof(FFortItemEntry)) || !PendingEntry.ItemDefinition)
        return;

    auto Row = IsWeaponInDataTable(PendingEntry.ItemDefinition, EFortWeaponUpgradeDirection::Vertical);
    if (!Row || Row->UpgradedWeaponDef != UpgradedWeaponDefinition)
        Row = IsWeaponInDataTable(PendingEntry.ItemDefinition, EFortWeaponUpgradeDirection::Horizontal);
    if (!Row || Row->UpgradedWeaponDef != UpgradedWeaponDefinition)
        return;

    auto WoodCost = GetUpgradeCost(Bench, &Row->WoodCost);
    auto MetalCost = GetUpgradeCost(Bench, &Row->MetalCost);
    auto BrickCost = GetUpgradeCost(Bench, &Row->BrickCost);

    if (WoodCost == -1 || MetalCost == -1 || BrickCost == -1)
        return;

    ConsumeResource(PlayerController, Bench->WoodItem, WoodCost);
    ConsumeResource(PlayerController, Bench->MetalItem, MetalCost);
    ConsumeResource(PlayerController, Bench->BrickItem, BrickCost);

    auto Inventory = PlayerController->WorldInventory;
    auto ItemGuid = PendingEntry.ItemGuid;
    auto Pawn = PlayerController->MyFortPawn;
    auto CurrentWeapon = Pawn ? Pawn->CurrentWeapon : nullptr;
    auto bWasEquipped = CurrentWeapon && IsSameGuid(CurrentWeapon->ItemEntryGuid, ItemGuid);

    for (auto& Entry : Inventory->Inventory.ReplicatedEntries)
    {
        if (IsSameGuid(Entry.ItemGuid, ItemGuid))
        {
            Remove(Inventory, ItemGuid);
            break;
        }
    }

    auto Item = GiveItem(Inventory, UpgradedWeaponDefinition, 1, PendingEntry.LoadedAmmo, PendingEntry.Level, true, true, PendingEntry.PhantomReserveAmmo, PendingEntry.StateValues);

    if (Item && bWasEquipped)
    {
        PlayerController->ServerExecuteInventoryItem(Item->ItemEntry.ItemGuid);
        PlayerController->ClientEquipItem(Item->ItemEntry.ItemGuid, true);
    }
}

void ABuildingItemWeaponUpgradeActor__Init()
{
    Hook<ABuildingItemWeaponUpgradeActor>(VFT::World::WeaponUpgrade_GrantOutput, GrantOutput);
}
