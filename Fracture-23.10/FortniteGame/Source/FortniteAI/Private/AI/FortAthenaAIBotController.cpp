#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/FortAthenaAIBotController.h"
#include "FortniteGame/Source/FortniteAI/Public/Athena/AI/Systems/AthenaAIServicePlayerBots.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortPlayerControllerAthena.h"
#include "FortniteGame/Source/FortniteGame/Public/FortKismetLibrary.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortPickup.h"

INIT_MODULE(AFortAthenaAIBotController);
INIT_TICKER(AFortAthenaAIBotController);

static void (*InitializeInventoryOG)(void*, TArray<FItemAndCount>*);
static void (*ApplyCosmeticLoadoutOG)(AFortAthenaAIBotController*, void*);
static void (*OnPossesedPawnDiedOG)(AFortAthenaAIBotController*, AActor*, float, AController*, AActor*, const FVector&, UPrimitiveComponent*, FName, const FVector&);
static void (*OnPawnDiedOG)(AFortAthenaAIBotController*, AFortPawn*, float, const FGameplayTagContainer&, const FGameplayEffectContextHandle&, AController*, AActor*, AActor*);
static void (*OnPawnAISpawnedOG)(AActor*, AFortAIPawn*);
static AController* (*GetSquadLeaderOG)(AFortAthenaAIBotController*);

static uint64 InventoryOwnerDelta = 0;
static std::unordered_map<AFortAthenaAIBotController*, double> ThankBusTimes;

static UClass* GetInventoryOwnerInterfaceClass()
{
    static auto GetInterfaceClass = NativeFn<UClass* (*)()>(Native::FortniteAI::GetInventoryOwnerInterfaceClass);

    if (auto InterfaceClass = IFortInventoryOwnerInterface::StaticClass())
        return InterfaceClass;

    return GetInterfaceClass ? GetInterfaceClass() : nullptr;
}

static void* GetInventoryOwner(AFortAthenaAIBotController* Controller)
{
    return Controller ? Controller->GetInterface(GetInventoryOwnerInterfaceClass()) : nullptr;
}

static AFortAthenaAIBotController* GetController(void* InventoryOwnerInterface)
{
    return (AFortAthenaAIBotController*)(uint64(InventoryOwnerInterface) - InventoryOwnerDelta);
}

static double GetWorldTime()
{
    auto World = UWorld::GetWorld();

    return World ? double(UGameplayStatics::GetTimeSeconds(World)) : 0.0;
}

static UFortAthenaAIRuntimeParameters_Inventory* GetInventoryRuntimeParameters(AFortAthenaAIBotController* Controller)
{
    auto RuntimeParametersComponent = Controller->CachedAIRuntimeParametersComponent;

    if (!RuntimeParametersComponent)
        return nullptr;

    for (auto& Pair : RuntimeParametersComponent->ExtractedRuntimeParameters)
    {
        auto RuntimeParameters = Pair.Value();

        if (RuntimeParameters && RuntimeParameters->IsA(UFortAthenaAIRuntimeParameters_Inventory::StaticClass()))
            return (UFortAthenaAIRuntimeParameters_Inventory*)RuntimeParameters;
    }

    return nullptr;
}

static bool CreateInventory(void* InventoryOwnerInterface)
{
    auto Controller = GetController(InventoryOwnerInterface);
    auto Inventory = SpawnActor<AFortInventory>(FVector{}, FRotator{}, Controller);

    if (!Inventory)
        return false;

    Inventory->InventoryType = EFortInventoryType::World;
    Controller->Inventory = Inventory;

    return true;
}

static UFortWorldItem* FindHarvestTool(AFortInventory* Inventory)
{
    for (int32 i = 0; i < Inventory->Inventory.ItemInstances.Num(); i++)
    {
        auto Item = Inventory->Inventory.ItemInstances.Data[i];
        auto ItemDefinition = Item ? (UFortItemDefinition*)Item->ItemEntry.ItemDefinition : nullptr;

        if (ItemDefinition && ItemDefinition->ItemType == EFortItemType::WeaponHarvest)
            return Item;
    }

    return nullptr;
}

static void EquipHarvestTool(AFortAthenaAIBotController* Controller)
{
    auto Inventory = Controller->Inventory;
    auto Pawn = Controller->PlayerBotPawn;
    auto Harvest = Inventory && Pawn ? FindHarvestTool(Inventory) : nullptr;

    if (Harvest && !Pawn->CurrentWeapon)
        Pawn->EquipWeaponDefinition((UFortWeaponItemDefinition*)Harvest->ItemEntry.ItemDefinition, Harvest->ItemEntry.ItemGuid, FGuid{}, false);
}

// The bot's harvesting tool: the pickaxe of its cosmetic loadout (set by the cosmetic component's OnSpawned, which runs before the
// inventory component's), else the default pickaxe players get.
static UFortItemDefinition* GetBotPickaxe(AFortAthenaAIBotController* Controller)
{
    static std::optional<UFortItemDefinition*> DefaultPickaxe;

    if (auto Pickaxe = Controller->CosmeticLoadoutBC.Pickaxe; Pickaxe && Pickaxe->WeaponDefinition)
        return (UFortItemDefinition*)Pickaxe->WeaponDefinition;

    return FindCachedObject(DefaultPickaxe, L"/Game/Athena/Items/Weapons/WID_Harvest_Pickaxe_Athena_C_T01.WID_Harvest_Pickaxe_Athena_C_T01");
}

// The match's starting items (building pieces, edit tool, materials...), skipping what the bot already has and a second harvesting tool.
// Called from InitializeInventory and OnPawnAISpawned: whichever runs first while the inventory exists hands them out.
static void GiveStartingItems(AFortInventory* Inventory)
{
    auto GameMode = (AFortGameModeAthena*)UWorld::GetWorld()->AuthorityGameMode;

    if (!Inventory || !GameMode || !GameMode->IsA(AFortGameModeAthena::StaticClass()))
        return;

    for (int32 i = 0; i < GameMode->StartingItems.Num(); i++)
    {
        auto& StartingItem = GameMode->StartingItems.Data[i];
        auto ItemDefinition = (UFortItemDefinition*)StartingItem.Item;

        if (!ItemDefinition || StartingItem.Count <= 0 || FindItemInstance(Inventory, ItemDefinition))
            continue;

        if (ItemDefinition->ItemType == EFortItemType::WeaponHarvest && FindHarvestTool(Inventory))
            continue;

        GiveItem(Inventory, ItemDefinition, StartingItem.Count);
    }
}

// 23.10: the runtime parameters lost bRemoveAllItemsOnInitialization, bAddStartingItemsToInventory and bGrantPickAxe (32.11 checked them).
// The native InitializeInventory (slot 4, 0xA0BBFEC) builds the cosmetic pickaxe list and then drops it: its item grant is compiled out of this
// client build, so every item is given here. It is still called afterwards for what it does do (reset the bot's slots and its blackboard key).
static void InitializeInventory(void* InventoryOwnerInterface, TArray<FItemAndCount>* Items)
{
    static int32 Logged = 0;

    auto Controller = GetController(InventoryOwnerInterface);
    auto InventoryRuntimeParameters = GetInventoryRuntimeParameters(Controller);

    if (InventoryRuntimeParameters && InventoryRuntimeParameters->bSkipInventoryInitialization)
        return InitializeInventoryOG(InventoryOwnerInterface, Items);

    if (!Controller->Inventory)
        CreateInventory(InventoryOwnerInterface);

    auto Inventory = Controller->Inventory;

    if (!Inventory)
    {
        if (Logged++ < 3)
            BotDiag("[FortniteAI] bot inventory: could not spawn an inventory for %s", Controller->GetName().c_str());

        return;
    }

    std::vector<FGuid> ItemGuids;

    for (int32 i = 0; i < Inventory->Inventory.ItemInstances.Num(); i++)
        if (auto Item = Inventory->Inventory.ItemInstances.Data[i])
            ItemGuids.push_back(Item->ItemEntry.ItemGuid);

    for (auto& ItemGuid : ItemGuids)
        Remove(Inventory, ItemGuid);

    for (int32 i = 0; Items && i < Items->Num(); i++)
    {
        auto& ItemAndCount = Items->Data[i];
        auto ItemDefinition = (UFortItemDefinition*)ItemAndCount.Item;

        if (!ItemDefinition || ItemAndCount.Count <= 0)
            continue;

        auto Stats = ItemDefinition->IsA(UFortWeaponItemDefinition::StaticClass()) ? GetStats((UFortWeaponItemDefinition*)ItemDefinition) : nullptr;

        GiveItem(Inventory, ItemDefinition, ItemAndCount.Count, Stats ? Stats->ClipSize : 0);
    }

    if (!FindHarvestTool(Inventory))
    {
        if (auto Pickaxe = GetBotPickaxe(Controller))
            GiveItem(Inventory, Pickaxe, 1);
    }

    GiveStartingItems(Inventory);
    EquipHarvestTool(Controller);

    // Native part: StartupInventory->Items = *Items (reused when the bot boards the bus), slot reset, blackboard key. It dereferences Items.
    if (Items)
        InitializeInventoryOG(InventoryOwnerInterface, Items);

    RefreshSlotItems(Controller);
    EquipHarvestTool(Controller);

    if (Logged < 3)
    {
        Logged++;

        auto Pawn = Controller->PlayerBotPawn;
        auto Harvest = FindHarvestTool(Inventory);

        BotDiag("[FortniteAI] bot inventory: %s has %d items (%d from the spawner), pickaxe %s, holding %s", Controller->GetName().c_str(), Inventory->Inventory.ItemInstances.Num(),
                Items ? Items->Num() : 0, Harvest ? Harvest->ItemEntry.ItemDefinition->GetName().c_str() : "NONE",
                Pawn && Pawn->CurrentWeapon ? Pawn->CurrentWeapon->GetName().c_str() : "nothing");
    }
}

// EFortWeaponType of a weapon definition (FindWeaponTypeForStats is not resolved for 23.10). The bot AI only counts a slot whose weapon type
// is 1..12 (ranged) as a usable weapon (0xA0B58C8 / 0xA0BAE34: "dec al; cmp al,0Bh"), and its weapon choice (0xA0B1CB8) looks the type up
// for accuracy data, so with 0 in every slot bots never thought they had a gun. The weapons' own Weapon.Ranged.* tags give the type.
static uint8 GetBotWeaponType(UFortItemDefinition* ItemDefinition)
{
    static std::unordered_map<UFortItemDefinition*, uint8> Cache;
    static const std::pair<const char*, uint8> TagTypes[] = {
        { "Ranged.Shotgun", 3 },  { "Ranged.SMG", 5 },      { "Ranged.Sniper", 6 },  { "Ranged.Pistol", 2 },
        { "Ranged.Assault", 4 },  { "Ranged.LMG", 11 },     { "Ranged.Minigun", 10 }, { "Ranged.Heavy.Rocket_Launcher", 8 },
        { "Ranged.Heavy.Grenade_Launcher", 7 }, { "Ranged.Crossbow", 9 }, { "Ranged.Bow", 9 }, { "Ranged.Biplane", 12 },
    };

    if (!ItemDefinition)
        return 0;

    if (ItemDefinition->ItemType == EFortItemType::WeaponHarvest)
        return 14;

    if (ItemDefinition->ItemType == EFortItemType::WeaponMelee)
        return 13;

    if (ItemDefinition->ItemType != EFortItemType::WeaponRanged)
        return 0;

    if (auto Found = Cache.find(ItemDefinition); Found != Cache.end())
        return Found->second;

    uint8 WeaponType = 0;
    FGameplayTagContainer Tags{};
    GetOwnedGameplayTags(ItemDefinition, Tags);

    for (int32 i = 0; i < Tags.GameplayTags.Num() && !WeaponType; i++)
    {
        auto TagName = Tags.GameplayTags.Data[i].TagName.ToString();

        if (TagName.find("Weapon.Ranged.") == std::string::npos)
            continue;

        for (auto& [Part, Type] : TagTypes)
        {
            if (TagName.find(Part) != std::string::npos)
            {
                WeaponType = Type;
                break;
            }
        }
    }

    FreeGameplayTags(Tags);
    Cache[ItemDefinition] = WeaponType;

    return WeaponType;
}

static void SetSlotItem(FFortBotInventoryInfo& Slot, UFortWorldItem* Item)
{
    static auto FindWeaponTypeForStats = NativeFn<uint8 (*)(const UFortItemDefinition*)>(Native::FortniteAI::FindWeaponTypeForStats);

    auto ItemDefinition = Item ? (UFortItemDefinition*)Item->ItemEntry.ItemDefinition : nullptr;

    Slot.ItemDefinition = ItemDefinition;
    Slot.FortItem = Item;
    *(uint8*)(uint64(&Slot) + Member::FortniteAI::BotInventoryInfo_ItemType) = ItemDefinition ? uint8(ItemDefinition->ItemType) : 0x7D;
    *(uint8*)(uint64(&Slot) + Member::FortniteAI::BotInventoryInfo_WeaponType) = !ItemDefinition ? 0 : FindWeaponTypeForStats ? FindWeaponTypeForStats(ItemDefinition) : GetBotWeaponType(ItemDefinition);
}

static bool IsRangedSlot(FFortBotInventoryInfo& Slot)
{
    auto WeaponType = *(uint8*)(uint64(&Slot) + Member::FortniteAI::BotInventoryInfo_WeaponType);

    return Slot.FortItem && WeaponType >= 1 && WeaponType <= 12;
}

void RefreshSlotItems(AFortAthenaAIBotController* Controller)
{
    auto Inventory = Controller->Inventory;

    if (!Inventory)
        return;

    auto& ItemInstances = Inventory->Inventory.ItemInstances;
    auto SlotItems = Controller->SlotItems;
    constexpr int32 NumSlots = sizeof(Controller->SlotItems) / sizeof(FFortBotInventoryInfo);

    for (int32 i = 0; i < NumSlots; i++)
        if (SlotItems[i].FortItem && !ItemInstances.Contains(SlotItems[i].FortItem))
            SetSlotItem(SlotItems[i], nullptr);

    for (int32 i = 0; i < ItemInstances.Num(); i++)
    {
        auto Item = ItemInstances.Data[i];
        auto ItemDefinition = Item ? (UFortItemDefinition*)Item->ItemEntry.ItemDefinition : nullptr;

        if (!ItemDefinition || (ItemDefinition->ItemType != EFortItemType::WeaponHarvest && !TakesQuickbarSlot(ItemDefinition)))
            continue;

        int32 FreeSlot = -1;
        int32 Slot = 0;

        for (; Slot < NumSlots && SlotItems[Slot].FortItem != Item; Slot++)
            if (FreeSlot < 0 && !SlotItems[Slot].FortItem)
                FreeSlot = Slot;

        if (Slot == NumSlots && FreeSlot >= 0)
            SetSlotItem(SlotItems[FreeSlot], Item);
    }
}

// 23.10: nothing native gives a bot pawn the outfit its controller picked (CosmeticLoadoutBC, filled by the cosmetic library's GetLoadout):
// only player and preview code calls the pawn's base loadout setter. Without it every bot pawn (warmup and the one it gets at the bus exit)
// fell back to the default body ("Failed to find mesh for character part Body ... CharacterPart None").
static void ApplyBotCosmetics(AFortAthenaAIBotController* Controller)
{
    static auto SetBaseCosmeticLoadout = NativeFn<void (*)(AFortPlayerPawn*, const FFortAthenaLoadout*, bool)>(Native::FortniteAI::Pawn_SetBaseCosmeticLoadout);
    static auto BaseCosmeticLoadoutName = FName(L"BaseCosmeticLoadout");
    static int32 Logged = 0;

    auto Pawn = Controller ? Controller->PlayerBotPawn : nullptr;
    auto& Loadout = Controller->CosmeticLoadoutBC;

    if (!SetBaseCosmeticLoadout || !Pawn || Pawn->bActorIsBeingDestroyed || !Loadout.Character || Pawn->BaseCosmeticLoadout.Character == Loadout.Character)
        return;

    SetBaseCosmeticLoadout(Pawn, &Loadout, true);
    UNetPushModelHelpers::MarkPropertyDirty(Pawn, BaseCosmeticLoadoutName);
    Pawn->ForceNetUpdate();

    if (Logged < 3)
    {
        Logged++;
        BotDiag("[FortniteAI] bot outfit: %s now wears %s (pawn base outfit %s)", Controller->GetName().c_str(), Loadout.Character->GetName().c_str(),
                Pawn->BaseCosmeticLoadout.Character ? Pawn->BaseCosmeticLoadout.Character->GetName().c_str() : "NONE");
    }
}

// The pawn a bot gets when it leaves the bus is a new one holding nothing, and a picked up gun only lands in the inventory. Hold the best
// gun if the bot has one, else the pickaxe. Only while it holds nothing or its pickaxe, so the behavior tree's own weapon choice stands.
void EquipBotWeapon(AFortAthenaAIBotController* Controller)
{
    static auto EquipBestWeapon = NativeFn<AFortWeapon* (*)(AFortAthenaAIBotController*)>(Native::Player::BotEquipBestWeapon);

    auto Pawn = Controller ? Controller->PlayerBotPawn : nullptr;

    if (!Pawn || !Controller->Inventory || Pawn->bActorIsBeingDestroyed || Pawn->bIsDBNO || (APawn*)Pawn != Controller->Pawn)
        return;

    auto CurrentData = Pawn->CurrentWeapon ? (UFortItemDefinition*)Pawn->CurrentWeapon->WeaponData : nullptr;

    if (CurrentData && CurrentData->ItemType != EFortItemType::WeaponHarvest)
        return;

    RefreshSlotItems(Controller);

    bool bHasGun = false;

    for (auto& Slot : Controller->SlotItems)
        bHasGun |= IsRangedSlot(Slot);

    if (bHasGun && EquipBestWeapon)
        EquipBestWeapon(Controller);

    if (!Pawn->CurrentWeapon)
        EquipHarvestTool(Controller);
}

static void TickBotWeapons()
{
    static uint64 NextCheckAt = 0;

    auto Now = GetTickCount64();

    if (Now < NextCheckAt)
        return;

    NextCheckAt = Now + 1000;

    auto World = UWorld::GetWorld();
    auto GameMode = World ? (AFortGameModeAthena*)World->AuthorityGameMode : nullptr;

    if (!GameMode || !GameMode->IsA(AFortGameModeAthena::StaticClass()))
        return;

    for (int32 i = 0; i < GameMode->AliveBots.Num(); i++)
    {
        auto Controller = GameMode->AliveBots.Data[i];
        auto Pawn = Controller ? Controller->PlayerBotPawn : nullptr;

        if (!Pawn || (APawn*)Pawn != Controller->Pawn)
            continue;

        ApplyBotCosmetics(Controller);

        // only once it has landed: nobody holds a weapon while skydiving or gliding
        if (Pawn->CurrentWeapon || Pawn->bIsSkydiving || Pawn->bIsParachuteOpen)
            continue;

        EquipBotWeapon(Controller);
    }
}

static bool RemoveInventoryItem(void* InventoryOwnerInterface, FGuid& ItemGuid, int32 Count, bool bForceRemoval, bool bForcePersistWhenEmpty)
{
    auto Controller = GetController(InventoryOwnerInterface);
    auto Inventory = Controller->Inventory;

    if (!Inventory || !RemoveInventoryItem(Inventory, ItemGuid, Count, bForceRemoval, bForcePersistWhenEmpty))
        return false;

    RefreshSlotItems(Controller);
    return true;
}

static void HandlePickupPostSpawnOnDeath(AActor* Controller, AFortPickup* Pickup, int32 RequestId)
{
    static auto HandlePickupPostSpawnOnDeathNative = NativeFn<void (*)(AActor*, AFortPickup*, int32)>(Native::FortniteAI::BotController_HandlePickupPostSpawnOnDeath);

    if (HandlePickupPostSpawnOnDeathNative)
        HandlePickupPostSpawnOnDeathNative(Controller, Pickup, RequestId);
}

static void DropInventoryItems(AFortAthenaAIBotController* Controller, AFortPawn* FortPawn)
{
    static auto ExternalShouldAlwaysDropItemOnDeathOrLogout = NativeFn<bool (*)(UFortWorldItem*, bool)>(Native::FortniteAI::Item_ShouldAlwaysDropOnDeathOrLogout);
    static auto ExternalShouldDropOrDestroyByItemType = NativeFn<void (*)(AController*, UFortWorldItemDefinition*, bool*, bool*)>(Native::FortniteAI::Item_ShouldDropOrDestroyByItemType);

    auto Inventory = Controller->Inventory;

    if (!Inventory || !FortPawn)
        return;

    TArray<UFortWorldItem*> ItemsToDropViaPickup;
    TArray<UFortWorldItem*> ItemsToDropViaDestruction;

    for (int32 i = 0; i < Inventory->Inventory.ItemInstances.Num(); i++)
    {
        auto Item = Inventory->Inventory.ItemInstances.Data[i];
        auto ItemDefinition = Item ? (UFortWorldItemDefinition*)Item->ItemEntry.ItemDefinition : nullptr;

        if (!ItemDefinition || !ItemDefinition->IsA(UFortWorldItemDefinition::StaticClass()))
            continue;

        bool bShouldDestroy = false;
        bool bShouldDrop = ExternalShouldAlwaysDropItemOnDeathOrLogout ? ExternalShouldAlwaysDropItemOnDeathOrLogout(Item, false) : CanBeDropped(ItemDefinition);

        if (ExternalShouldDropOrDestroyByItemType)
            ExternalShouldDropOrDestroyByItemType(Controller, ItemDefinition, &bShouldDrop, &bShouldDestroy);

        if (!bShouldDrop && !bShouldDestroy)
            continue;

        auto DropBehavior = ItemDefinition->DropBehavior;

        if (bShouldDestroy || (DropBehavior != EWorldItemDropBehavior::DropAsPickup && DropBehavior != EWorldItemDropBehavior::DropAsPickupEvenWhenEmpty &&
                               (DropBehavior != EWorldItemDropBehavior::DropAsPickupDestroyOnEmpty || Item->ItemEntry.Count <= 0)))
            ItemsToDropViaDestruction.Add(Item);
        else
            ItemsToDropViaPickup.Add(Item);
    }

    DropItemsAsPickups(ItemsToDropViaPickup, FortPawn, Inventory, Controller, HandlePickupPostSpawnOnDeath);

    for (int32 i = 0; i < ItemsToDropViaDestruction.Num(); i++)
    {
        auto Item = ItemsToDropViaDestruction.Data[i];
        auto ItemGuid = Item->ItemEntry.ItemGuid;

        RemoveInventoryItem(GetInventoryOwner(Controller), ItemGuid, Item->ItemEntry.Count, true, false);
    }

    ItemsToDropViaPickup.Free();
    ItemsToDropViaDestruction.Free();
}

static void DropLootOnDeath(AFortAthenaAIBotController* Controller, AFortPawn* FortPawn)
{
    if (FortPawn)
    {
        auto LoopStateComponent = (UFortAthenaNPCLoopStateComponent*)FortPawn->GetComponentByClass(UFortAthenaNPCLoopStateComponent::StaticClass());

        if (LoopStateComponent && LoopStateComponent->bSpawnOutsideTheLoop)
            return;
    }

    auto InventoryRuntimeParameters = GetInventoryRuntimeParameters(Controller);
    auto AbilitySystemComponent = FortPawn ? FortPawn->AbilitySystemComponent : nullptr;
    TArray<AFortPickup*> SpawnedPickups;

    if (InventoryRuntimeParameters && (InventoryRuntimeParameters->LootInfo.DataTable || InventoryRuntimeParameters->LootInfo.RowName.ComparisonIndex) && AbilitySystemComponent)
    {
        auto& LootInfo = InventoryRuntimeParameters->LootInfo;
        FFortAthenaAILootInfoDataTableRow* LootInfoRow = nullptr;

        if (LootInfo.DataTable)
        {
            for (auto& Row : LootInfo.DataTable->RowMap)
            {
                if (Row.Key() == LootInfo.RowName)
                {
                    LootInfoRow = (FFortAthenaAILootInfoDataTableRow*)Row.Value();
                    break;
                }
            }
        }

        if (LootInfoRow && LootInfoRow->LootDroppingBehaviors.Num() > 0)
        {
            auto Location = FortPawn->K2_GetActorLocation();
            FGameplayTagContainer OwnedGameplayTags{};
            GetOwnedGameplayTags(FortPawn, OwnedGameplayTags);

            auto& LootDroppingBehaviors = LootInfoRow->LootDroppingBehaviors;

            for (int32 i = 0; i < LootDroppingBehaviors.Num(); i++)
            {
                auto& LootDroppingBehavior = LootDroppingBehaviors.Data[i];

                if (!UBlueprintGameplayTagLibrary::IsTagQueryEmpty(LootDroppingBehavior.OptionalTagQuery) &&
                    !UBlueprintGameplayTagLibrary::DoesContainerMatchTagQuery(OwnedGameplayTags, LootDroppingBehavior.OptionalTagQuery))
                    continue;

                if (LootDroppingBehavior.bShouldDropInventoryOnDeath)
                    DropInventoryItems(Controller, FortPawn);

                auto& LootTiers = LootDroppingBehavior.LootTiers;

                if (!LootDroppingBehavior.bShouldDropLootOnDeath)
                    continue;

                for (int32 Tier = 0; Tier < LootTiers.Num(); Tier++)
                {
                    TArray<FFortItemEntry*> LootDrops{};

                    ChooseLootForContainer(LootDrops, LootTiers.Data[Tier]);

                    for (int32 j = 0; j < LootDrops.Num(); j++)
                    {
                        if (auto Pickup = SpawnPickup(Location, *LootDrops.Data[j], EFortPickupSourceTypeFlag::Tossed, EFortPickupSpawnSource::Unset, FortPawn))
                            SpawnedPickups.Add(Pickup);

                        free(LootDrops.Data[j]);
                    }

                    LootDrops.Free();
                }
            }

            FreeGameplayTags(OwnedGameplayTags);
        }
    }
    else if (FortPawn && FortPawn->IsA(AFortPlayerPawnAthena::StaticClass()) && ((AFortPlayerPawnAthena*)FortPawn)->bShouldDropItemsOnDeath)
        DropInventoryItems(Controller, FortPawn);

    Controller->NotifyPickupsSpawnedOnDeath(SpawnedPickups, -1);
    SpawnedPickups.Free();
}

static AFortPlayerStateAthena* GetAthenaPlayerState(AController* Controller)
{
    auto PlayerState = Controller ? Controller->PlayerState : nullptr;

    return PlayerState && PlayerState->IsA(AFortPlayerStateAthena::StaticClass()) ? (AFortPlayerStateAthena*)PlayerState : nullptr;
}

static AFortPlayerPawnAthena* GetAthenaPawn(AController* Controller)
{
    auto Pawn = Controller ? Controller->Pawn : nullptr;

    return Pawn && Pawn->IsA(AFortPlayerPawnAthena::StaticClass()) ? (AFortPlayerPawnAthena*)Pawn : nullptr;
}

static void OnPawnDied(AFortAthenaAIBotController* Controller, AFortPawn* DeadPawn, float Damage, const FGameplayTagContainer& DamageTags, const FGameplayEffectContextHandle& EffectContext,
                       AController* InstigatedBy, AActor* DamageCauser, AActor* KillerActor)
{
    auto PlayerState = GetAthenaPlayerState(Controller);

    if (DeadPawn && (AFortPawn*)Controller->PlayerBotPawn == DeadPawn && Controller->bIsAnAthenaGameParticipant && PlayerState)
        ReportDeath(Controller, PlayerState, (AFortPlayerPawnAthena*)DeadPawn, GetAthenaPlayerState(InstigatedBy), GetAthenaPawn(InstigatedBy), DamageTags);

    OnPawnDiedOG(Controller, DeadPawn, Damage, DamageTags, EffectContext, InstigatedBy, DamageCauser, KillerActor);
}

// 23.10 signature: (DamagedActor, Damage, InstigatedBy, DamageCauser, HitLocation, HitComponent, BoneName, Momentum)
static void OnPossesedPawnDied(AFortAthenaAIBotController* Controller, AActor* DamagedActor, float Damage, AController* InstigatedBy, AActor* DamageCauser, const FVector& HitLocation,
                               UPrimitiveComponent* HitComponent, FName BoneName, const FVector& Momentum)
{
    auto PlayerState = GetAthenaPlayerState(Controller);
    auto Pawn = (AFortPawn*)Controller->PlayerBotPawn;

    ThankBusTimes.erase(Controller);

    if (!DamagedActor || (AActor*)Pawn != DamagedActor || !Controller->bIsAnAthenaGameParticipant || !PlayerState)
        return OnPossesedPawnDiedOG(Controller, DamagedActor, Damage, InstigatedBy, DamageCauser, HitLocation, HitComponent, BoneName, Momentum);

    auto GameMode = (AFortGameModeAthena*)UWorld::GetWorld()->AuthorityGameMode;
    auto KillerPlayerState = GetAthenaPlayerState(InstigatedBy);
    auto KillerPawn = GetAthenaPawn(InstigatedBy);
    auto bWasAlive = GameMode && GameMode->IsA(AFortGameModeAthena::StaticClass()) && GameMode->AliveBots.Contains(Controller);

    if constexpr (Native::FortniteAI::BotController_DropLootOnDeath == 0)
        DropLootOnDeath(Controller, Pawn);

    if constexpr (Native::FortniteAI::BotController_OnPawnDied == 0)
    {
        FGameplayTagContainer DeathTags{};
        GetOwnedGameplayTags(Pawn, DeathTags);
        ReportDeath(Controller, PlayerState, (AFortPlayerPawnAthena*)Pawn, KillerPlayerState, KillerPawn, DeathTags);
        FreeGameplayTags(DeathTags);
    }

    OnPossesedPawnDiedOG(Controller, DamagedActor, Damage, InstigatedBy, DamageCauser, HitLocation, HitComponent, BoneName, Momentum);

    if (bWasAlive && !GameMode->AliveBots.Contains(Controller))
        ReportElimination(GameMode, PlayerState, KillerPlayerState, KillerPawn, GetKillerWeapon(DamageCauser), PlayerState->DeathInfo.DeathCause);
}

// 23.10: names and starting items are handed out once the AI pawn is possessed
static void OnPawnAISpawned(AActor* Actor, AFortAIPawn* AIPawn)
{
    OnPawnAISpawnedOG(Actor, AIPawn);

    auto Controller = AIPawn ? (AFortAthenaAIBotController*)AIPawn->Controller : nullptr;

    if (!Controller || !Controller->IsA(AFortAthenaAIBotController::StaticClass()) || !Controller->bIsAnAthenaGameParticipant)
        return;

    AssignPlayerBotName(Controller);
    ApplyBotCosmetics(Controller);

    auto Inventory = Controller->Inventory;

    if (!Inventory)
        return;

    GiveStartingItems(Inventory);
    RefreshSlotItems(Controller);
    EquipHarvestTool(Controller);
}

// 23.10: squad logic asks for a leader before teams are filled; a lone bot leads itself
static AController* GetSquadLeader(AFortAthenaAIBotController* Controller)
{
    auto SquadLeader = GetSquadLeaderOG(Controller);

    return SquadLeader ? SquadLeader : Controller;
}

static void ApplyCosmeticLoadout(AFortAthenaAIBotController* Controller, void* CosmeticLoadout)
{
    static auto ApplyCharacterCustomization = NativeFn<void (*)(APlayerState*, AFortPawn*, bool)>(Native::FortniteAI::PlayerState_ApplyCharacterCustomization);

    ApplyCosmeticLoadoutOG(Controller, CosmeticLoadout);

    if (Controller->PlayerState && Controller->PlayerBotPawn && ApplyCharacterCustomization)
        ApplyCharacterCustomization(Controller->PlayerState, nullptr, false);
}

static bool IsLateGameBot(AFortAthenaAIBotController* Controller)
{
    return bLateGame && Controller->bIsAnAthenaGameParticipant && Controller->PlayerBotPawn && Controller->Inventory;
}

static void GiveBotLateGameLoadout(AFortAthenaAIBotController* Controller)
{
    GiveLateGameLoadout(Controller->Inventory, Controller->PlayerBotPawn);
    RefreshSlotItems(Controller);
}

static bool (*RestartBotOG)(AFortAthenaAIBotController*, AActor*, const FVector*);
static bool RestartBot(AFortAthenaAIBotController* Controller, AActor* StartSpot, const FVector* Location)
{
    auto bRestarted = RestartBotOG(Controller, StartSpot, Location);

    if (bRestarted && IsLateGameBot(Controller))
    {
        PlaceLateGamePawn(Controller, Controller->PlayerBotPawn);
        GiveBotLateGameLoadout(Controller);
    }

    return bRestarted;
}

static void (*RespawnPlayerAfterDeathOG)(AFortAthenaAIBotController*, const FVector*, const FRotator*, float, bool);
static void RespawnPlayerAfterDeath(AFortAthenaAIBotController* Controller, const FVector* RespawnLocation, const FRotator* RespawnRotation, float RespawnCameraDist, bool bBeginSkydiving)
{
    RespawnPlayerAfterDeathOG(Controller, RespawnLocation, RespawnRotation, RespawnCameraDist, bBeginSkydiving);

    if (IsLateGameBot(Controller))
        GiveBotLateGameLoadout(Controller);
}

static float FRand()
{
    return float(rand() & 0x7FFF) * (1.f / 32767.f);
}

static UFortControllerComponent_Aircraft* FindAircraftComponent(AController* Controller)
{
    return (UFortControllerComponent_Aircraft*)Controller->GetComponentByClass(UFortControllerComponent_Aircraft::StaticClass());
}

static void SetBlackboardBool(AFortAthenaAIBotController* Controller, const wchar_t* KeyName, bool bValue)
{
    if (Controller->Blackboard)
        Controller->Blackboard->SetValueAsBool(FName(KeyName), bValue);
}

// 23.10: the bus is boarded through the deployment console's static ForcePlayerEnterAircraft
static void ForcePlayerEnterAircraft(AController* Controller, AFortAthenaAircraft* Aircraft)
{
    static auto Function = FindObject<UFunction>(L"/Script/DeploymentConsole.DeploymentConsoleComponent:ForcePlayerEnterAircraft");
    static auto Class = FindObject<UClass>(L"/Script/DeploymentConsole.DeploymentConsoleComponent");

    if (!Function || !Class || !Class->ClassDefaultObject)
        return;

    struct
    {
        AController* InController;
        AFortAthenaAircraft* InAircraft;
    } Params{ Controller, Aircraft };

    Class->ClassDefaultObject->ProcessEvent(Function, &Params);
}

void EnterAircraft(AFortAthenaAIBotController* Controller, AFortAthenaAircraft* Aircraft)
{
    static auto EnterAircraftComponent = NativeFn<void (*)(UFortControllerComponent_Aircraft*, AFortAthenaAircraft*)>(Native::FortniteAI::AircraftComponent_EnterAircraft);

    auto AircraftComponent = FindAircraftComponent(Controller);

    if (AircraftComponent && !AircraftComponent->CurrentAircraft)
    {
        if (EnterAircraftComponent)
            EnterAircraftComponent(AircraftComponent, Aircraft);
        else
            ForcePlayerEnterAircraft(Controller, Aircraft);
    }

    auto Service = Controller->CachedAIServicePlayerBots;

    if (Service && Service->ThankBusDriverProbability.Evaluate() > FRand())
    {
        auto MaxTime = Service->ThankBusDriverMaxTime.Evaluate();
        auto MinTime = Service->ThankBusDriverMinTime.Evaluate();
        auto Delay = MinTime + FRand() * (MaxTime - MinTime);

        if (Delay > 0.f)
            ThankBusTimes[Controller] = GetWorldTime() + Delay;
    }

    SetBlackboardBool(Controller, L"AIEvaluator_Global_IsInBus", true);
    SetBlackboardBool(Controller, L"AIEvaluator_Global_HasEverJumpedFromBusKey", false);

    if (auto PlayerState = GetAthenaPlayerState(Controller))
        PlayerState->bHasEverSkydivedFromBusAndLanded = false;
}

void ExitAircraft(AFortAthenaAIBotController* Controller)
{
    static auto KickFromAircraft = NativeFn<void (*)(UFortControllerComponent_Aircraft*)>(Native::FortniteAI::AircraftComponent_KickFromAircraft);

    auto AircraftComponent = FindAircraftComponent(Controller);

    if (!AircraftComponent || !AircraftComponent->CurrentAircraft)
        return;

    if (KickFromAircraft)
        KickFromAircraft(AircraftComponent);
    else
        AircraftComponent->ServerAttemptAircraftJump(Controller->GetControlRotation());

    ThankBusTimes.erase(Controller);

    SetBlackboardBool(Controller, L"AIEvaluator_Global_IsInBus", false);
    SetBlackboardBool(Controller, L"AIEvaluator_Global_HasEverJumpedFromBusKey", true);
}

static void TickThankBusDriver()
{
    auto Now = GetWorldTime();

    for (auto It = ThankBusTimes.begin(); It != ThankBusTimes.end();)
    {
        if (Now < It->second)
        {
            ++It;
            continue;
        }

        auto Controller = It->first;
        auto PlayerState = GetAthenaPlayerState(Controller);
        auto AircraftComponent = FindAircraftComponent(Controller);

        if (AircraftComponent && AircraftComponent->CurrentAircraft && PlayerState && !PlayerState->bThankedBusDriver)
            Controller->ThankBusDriver();

        It = ThankBusTimes.erase(It);
    }
}

enum class EBotNavigationStage : uint8
{
    WaitingForRelease,
    WaitingForRegistration,
    Building,
    Done
};

static EBotNavigationStage BotNavigationStage = EBotNavigationStage::WaitingForRelease;
static UNavigationSystemBase* BotNavigationSystem = nullptr;
static int32 NavDataCountBeforeSpawn = 0;
static uint64 StageTime = 0;
static bool bBoundsReannounced = false;

void AFortAthenaAIBotController__Init()
{
    Hook(ImageBase + Native::FortniteAI::BotController_ApplyCosmeticLoadout, ApplyCosmeticLoadout, ApplyCosmeticLoadoutOG);
    Hook(ImageBase + Native::FortniteAI::BotController_DropLootOnDeath, DropLootOnDeath);
    Hook(ImageBase + Native::FortniteAI::BotController_DropInventoryItems, DropInventoryItems);
    Hook(ImageBase + Native::FortniteAI::BotController_OnPawnDied, OnPawnDied, OnPawnDiedOG);
    Hook(ImageBase + Native::FortniteAI::OnPossesedPawnDied, OnPossesedPawnDied, OnPossesedPawnDiedOG);
    Hook(ImageBase + Native::FortniteAI::OnPawnAISpawned, OnPawnAISpawned, OnPawnAISpawnedOG);
    Hook(ImageBase + Native::FortniteAI::GetSquadLeader, GetSquadLeader, GetSquadLeaderOG);
    Hook(ImageBase + Native::FortniteAI::BotController_RestartBot, RestartBot, RestartBotOG);
    Hook(ImageBase + Native::FortniteAI::BotController_RespawnPlayerAfterDeath, RespawnPlayerAfterDeath, RespawnPlayerAfterDeathOG);

    auto DefaultController = AFortAthenaAIBotController::GetDefaultObj();
    auto InventoryOwnerInterface = GetInventoryOwner(DefaultController);

    if (!InventoryOwnerInterface)
        return (void)printf("[FortniteAI] bot inventory owner interface not found, inventory hooks skipped\n");

    InventoryOwnerDelta = uint64(InventoryOwnerInterface) - uint64(DefaultController);

    auto InventoryOwnerInterfaceVft = *(void***)InventoryOwnerInterface;

    InitializeInventoryOG = decltype(InitializeInventoryOG)(InventoryOwnerInterfaceVft[VFT::FortniteAI::InventoryOwner_InitializeInventory]);
    VirtualSwap(InventoryOwnerInterfaceVft, VFT::FortniteAI::InventoryOwner_InitializeInventory, (void*)InitializeInventory);
    VirtualSwap(InventoryOwnerInterfaceVft, VFT::FortniteAI::InventoryOwner_CreateInventory, (void*)CreateInventory);
    VirtualSwap(InventoryOwnerInterfaceVft, VFT::FortniteAI::InventoryOwner_RemoveInventoryItem, (void*)(bool (*)(void*, FGuid&, int32, bool, bool))RemoveInventoryItem);
}

void AFortAthenaAIBotController__Tick()
{
    auto World = UWorld::GetWorld();
    auto NavigationSystem = World ? (UNavigationSystemV1*)World->NavigationSystem : nullptr;

    if (!ThankBusTimes.empty())
        TickThankBusDriver();

    TickBotWeapons();

    if (!NavigationSystem)
        return;

    if (NavigationSystem != BotNavigationSystem)
    {
        BotNavigationSystem = NavigationSystem;
        BotNavigationStage = EBotNavigationStage::WaitingForRelease;
        bBoundsReannounced = false;
        ThankBusTimes.clear();
    }

    if (BotNavigationStage == EBotNavigationStage::Done)
        return;

    auto AISystem = (UFortAISystem*)World->AISystem;

    if (!AISystem || !AISystem->IsA(UFortAISystem::StaticClass()) || !AISystem->AIServiceManager)
        return;

    auto& AIServices = AISystem->AIServiceManager->AIServices;
    bool bPlayerBotsRegistered = false;

    for (int32 i = 0; i < AIServices.Num(); i++)
        if (AIServices.Data[i] && AIServices.Data[i]->Class == UAthenaAIServicePlayerBots::StaticClass())
            bPlayerBotsRegistered = true;

    if (!bPlayerBotsRegistered)
        return;

    auto Now = GetTickCount64();
    auto& NavDataSet = NavigationSystem->NavDataSet;

    if (BotNavigationStage == EBotNavigationStage::WaitingForRelease)
    {
        if (NavDataSet.Num() > 0)
        {
            BotNavigationStage = EBotNavigationStage::Done;
            return;
        }

        if (UAthenaNavSystem::IsInitialNavigationLockActive(World) || (UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World) && !UNavigationSystemV1::IsNavigationBeingBuilt(World)))
            return;

        NavDataCountBeforeSpawn = NavDataSet.Num();

        if constexpr (VFT::FortniteAI::NavigationSystem_SpawnMissingNavData != 0)
            ((void (*)(UNavigationSystemV1*))NavigationSystem->VTable[VFT::FortniteAI::NavigationSystem_SpawnMissingNavData])(NavigationSystem);
        else
        {
            BotNavigationStage = EBotNavigationStage::Done;
            return;
        }

        BotNavigationStage = EBotNavigationStage::WaitingForRegistration;
        StageTime = Now;
        return;
    }

    if (BotNavigationStage == EBotNavigationStage::WaitingForRegistration)
    {
        if (NavDataSet.Num() > NavDataCountBeforeSpawn)
        {
            BotNavigationStage = EBotNavigationStage::Building;
            StageTime = Now;
        }
        else if (Now - StageTime >= 15000)
            BotNavigationStage = EBotNavigationStage::Done;

        return;
    }

    if (UNavigationSystemV1::IsNavigationBeingBuilt(World))
    {
        BotNavigationStage = EBotNavigationStage::Done;
        return;
    }

    if (!bBoundsReannounced && Now - StageTime >= 5000)
    {
        TArray<ANavMeshBoundsVolume*> Volumes;
        GetAll<ANavMeshBoundsVolume>(Volumes);

        for (int32 i = 0; i < Volumes.Num(); i++)
            if (Volumes.Data[i] && (*(uint32*)&Volumes.Data[i]->SupportedAgents & *(uint32*)&NavigationSystem->SupportedAgentsMask))
                NavigationSystem->OnNavigationBoundsUpdated(Volumes.Data[i]);

        Volumes.Free();

        bBoundsReannounced = true;
        StageTime = Now;
    }
    else if (bBoundsReannounced && Now - StageTime >= 10000)
        BotNavigationStage = EBotNavigationStage::Done;
}
