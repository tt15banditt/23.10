#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"
#include <objbase.h>

static bool operator==(const FGuid& Left, const FGuid& Right)
{
    return Left.A == Right.A && Left.B == Right.B && Left.C == Right.C && Left.D == Right.D;
}

static bool IsValidGuid(const FGuid& Guid)
{
    return Guid.A != 0 || Guid.B != 0 || Guid.C != 0 || Guid.D != 0;
}

// 23.10 SDK has no FFastArraySerializer helpers (UE 5.1 layout: ItemMap at the start, the rest in Member::Player)
static void MarkArrayDirty(FFastArraySerializer& Array)
{
    reinterpret_cast<TMap<int32, int32>*>(&Array)->Reset();

    if (++Array.ArrayReplicationKey == -1)
        Array.ArrayReplicationKey++;

    *(int32*)(uint64(&Array) + Member::Player::FastArray_CachedNumItems) = -1;
    *(int32*)(uint64(&Array) + Member::Player::FastArray_CachedNumItemsToConsiderForWriting) = -1;
}

static void MarkItemDirty(FFastArraySerializer& Array, FFastArraySerializerItem& Item)
{
    auto& IDCounter = *(int32*)(uint64(&Array) + Member::Player::FastArray_IDCounter);

    if (Item.ReplicationID == -1)
    {
        Item.ReplicationID = ++IDCounter;

        if (IDCounter == -1)
            IDCounter++;
    }

    Item.ReplicationKey++;
    MarkArrayDirty(Array);
}

UFortWorldItem* FindItemInstance(AFortInventory* Inventory, const FGuid& ItemGuid)
{
    for (auto Instance : Inventory->Inventory.ItemInstances)
    {
        if (Instance->ItemEntry.ItemGuid == ItemGuid)
            return Instance;
    }

    return nullptr;
}

UFortWorldItem* FindItemInstance(AFortInventory* Inventory, const UFortItemDefinition* ItemDefinition)
{
    for (auto Instance : Inventory->Inventory.ItemInstances)
    {
        if (Instance->ItemEntry.ItemDefinition == ItemDefinition)
            return Instance;
    }

    return nullptr;
}

FFortItemEntry* FindReplicatedEntry(AFortInventory* Inventory, const FGuid& ItemGuid)
{
    for (auto& ReplicatedEntry : Inventory->Inventory.ReplicatedEntries)
    {
        if (ReplicatedEntry.ItemGuid == ItemGuid)
            return &ReplicatedEntry;
    }

    return nullptr;
}

FFortItemEntry* FindReplicatedEntry(AFortInventory* Inventory, const UFortItemDefinition* ItemDefinition)
{
    for (auto& ReplicatedEntry : Inventory->Inventory.ReplicatedEntries)
    {
        if (ReplicatedEntry.ItemDefinition == ItemDefinition)
            return &ReplicatedEntry;
    }

    return nullptr;
}

template <typename T>
static void CopyRawArray(TArray<T>& Array, const TArray<T>& Source)
{
    if (Source.Num() <= 0)
        return;

    if (Array.Data)
        FMemory::Free(Array.Data);

    Array.Data = nullptr;

    if (Source.Data)
    {
        Array.Data = (T*)FMemory::Malloc(uint64(Source.Num()) * sizeof(T));
        memcpy(Array.Data, Source.Data, uint64(Source.Num()) * sizeof(T));
    }

    Array.NumElements = Array.MaxElements = Source.Num();
}

template <typename T>
static void DuplicateRawArray(TArray<T>& Array)
{
    auto Source = Array;

    Array.Data = nullptr;
    Array.NumElements = Array.MaxElements = 0;
    CopyRawArray(Array, Source);
}

template <typename T>
static void FreeRawArray(TArray<T>& Array)
{
    if (Array.Data)
        FMemory::Free(Array.Data);

    Array.Data = nullptr;
    Array.NumElements = Array.MaxElements = 0;
}

static void FreeEntryMemory(FFortItemEntry* Entry)
{
    for (auto& Definition : Entry->AlterationDefinitions)
        FreeRawArray(*(TArray<wchar_t>*)&Definition);

    FreeRawArray(Entry->AlterationDefinitions);
    FreeRawArray(Entry->SavedWeaponModSlots);
    FreeRawArray(*(TArray<wchar_t>*)&Entry->ItemSource);
    FreeRawArray(*(TArray<wchar_t>*)&Entry->GiftingInfo.PlayerName);
    FreeRawArray(Entry->StateValues);
    FreeRawArray(Entry->AlterationInstances);
    FreeRawArray(Entry->WeaponModSlots);
    FreeRawArray(Entry->GenericAttributeValues);
}

static FFortItemEntry* ConstructItemEntry(FFortItemEntry* Entry)
{
    static auto ConstructItemEntryFn = NativeFn<FFortItemEntry* (*)(FFortItemEntry*)>(Native::Player::ConstructItemEntry);

    if (ConstructItemEntryFn)
        return ConstructItemEntryFn(Entry);

    memset((void*)Entry, 0, sizeof(FFortItemEntry));
    Entry->ReplicationID = -1;
    Entry->ReplicationKey = -1;
    Entry->MostRecentArrayReplicationKey = -1;
    Entry->Durability = 1.f;
    Entry->GameplayAbilitySpecHandle.Handle = -1;
    Entry->ParentInventory.ObjectIndex = -1;
    Entry->OrderIndex = -1;
    Entry->PickupVariantIndex = -1;
    Entry->ItemVariantDataMappingIndex = -1;

    return Entry;
}

static void DestroyItemEntry(FFortItemEntry* Entry)
{
    static auto DestroyItemEntryFn = NativeFn<void (*)(FFortItemEntry*)>(Native::Player::DestroyItemEntry);

    if (DestroyItemEntryFn)
        return DestroyItemEntryFn(Entry);

    FreeEntryMemory(Entry);
}

static void AssignItemEntry(FFortItemEntry* Entry, const FFortItemEntry* Source)
{
    static auto AssignItemEntryFn = NativeFn<FFortItemEntry* (*)(FFortItemEntry*, const FFortItemEntry*)>(Native::Player::AssignItemEntry);

    if (AssignItemEntryFn)
    {
        AssignItemEntryFn(Entry, Source);
        return;
    }

    if (Entry == Source)
        return;

    // Fallback without FFortItemEntry::operator=: copy the POD fields, deep copy the plain arrays, drop the string/soft data
    FFastArraySerializerItem RepItem = *Entry;
    uint8 NativeTail[sizeof(Entry->Pad_148)];
    memcpy(NativeTail, Entry->Pad_148, sizeof(NativeTail));

    FreeEntryMemory(Entry);
    memcpy((void*)Entry, (const void*)Source, sizeof(FFortItemEntry));

    *(FFastArraySerializerItem*)Entry = RepItem;
    memcpy(Entry->Pad_148, NativeTail, sizeof(NativeTail));
    memset((void*)&Entry->AlterationDefinitions, 0, sizeof(Entry->AlterationDefinitions));
    memset((void*)&Entry->ItemSource, 0, sizeof(Entry->ItemSource));
    memset((void*)&Entry->GiftingInfo.PlayerName, 0, sizeof(Entry->GiftingInfo.PlayerName));
    memset((void*)&Entry->WrapOverride, 0, sizeof(Entry->WrapOverride));
    DuplicateRawArray(Entry->SavedWeaponModSlots);
    DuplicateRawArray(Entry->StateValues);
    DuplicateRawArray(Entry->AlterationInstances);
    DuplicateRawArray(Entry->WeaponModSlots);
    DuplicateRawArray(Entry->GenericAttributeValues);
}

void SetStateValueConstObject(FFortItemEntry& Entry, const FGameplayTag& StateType, const UObject* Object)
{
    // 23.10 FFortItemEntry has no StateValuesConstObject
}

void CopyWeaponModsFrom(FFortItemEntry& Entry, const FFortItemEntry& Source)
{
    if (&Source == &Entry)
        return;

    CopyRawArray(Entry.WeaponModSlots, Source.WeaponModSlots);
}

static void InitializeWeaponModSlots(FFortItemEntry& Entry, const UFortWeaponItemDefinition* WeaponDefinition)
{
    if (!WeaponDefinition || Entry.WeaponModSlots.Num() > 0)
        return;

    CopyRawArray(Entry.WeaponModSlots, WeaponDefinition->WeaponModSlots);
}

bool CanBeDropped(const UFortItemDefinition* ItemDefinition)
{
    return ItemDefinition && ItemDefinition->IsA(UFortWorldItemDefinition::StaticClass()) && ((UFortWorldItemDefinition*)ItemDefinition)->bCanBeDropped;
}

static void NotifyItemAdded(UFortWorldItem* Item, AFortInventory* Inventory)
{
    if constexpr (VFT::Player::WorldItem_OnAddedToInventory != 0)
    {
        if (auto Interface = Inventory->Owner ? Inventory->Owner->GetInterface(IFortInventoryOwnerInterface::StaticClass()) : nullptr)
            ((bool (*)(const UFortWorldItem*, const void*))((UObject*)Item)->VTable[VFT::Player::WorldItem_OnAddedToInventory])(Item, Interface);
    }
}

static void NotifyItemRemoved(UFortWorldItem* Item, AFortInventory* Inventory)
{
    if constexpr (VFT::Player::WorldItem_OnRemovedFromInventory != 0)
    {
        if (auto Interface = Inventory->Owner ? Inventory->Owner->GetInterface(IFortInventoryOwnerInterface::StaticClass()) : nullptr)
            ((bool (*)(const UFortWorldItem*, const void*, uint32_t))((UObject*)Item)->VTable[VFT::Player::WorldItem_OnRemovedFromInventory])(Item, Interface, Item->ItemEntry.Count);
    }
}

UFortWorldItem* GiveItem(AFortInventory* Inventory, const UFortItemDefinition* ItemDefinition, int Count, int LoadedAmmo, int Level, bool bNotifyPlayer, bool bUpdateInventory, int PhantomReserveAmmo,
                         TArray<FFortItemEntryStateValue> StateValues, const FFortItemEntry* SourceEntry)
{
    if (!Inventory || !ItemDefinition || !Count)
        return nullptr;

    auto MaxStack = ItemDefinition->GetMaxStackSize(nullptr);

    for (int i = 0; MaxStack > 1 && Count > 0 && i < Inventory->Inventory.ReplicatedEntries.Num(); i++)
    {
        auto& ReplicatedEntry = Inventory->Inventory.ReplicatedEntries[i];

        if (ReplicatedEntry.ItemDefinition != ItemDefinition || ReplicatedEntry.Count >= MaxStack)
            continue;

        auto Instance = FindItemInstance(Inventory, ReplicatedEntry.ItemGuid);

        if (!Instance)
            continue;

        auto Added = (std::min)(Count, MaxStack - ReplicatedEntry.Count);

        ReplicatedEntry.Count += Added;
        Instance->ItemEntry.Count = ReplicatedEntry.Count;
        Count -= Added;

        if (bUpdateInventory)
        {
            UpdateEntry(Inventory, ReplicatedEntry);
            Instance->ItemEntry.bIsDirty = true;
        }

        if (Count <= 0)
            return Instance;
    }

    auto Item = (UFortWorldItem*)ItemDefinition->CreateTemporaryItemInstanceBP(Count, Level);

    if (!Item)
        return nullptr;

    if (Inventory->Owner && Inventory->Owner->IsA(AFortPlayerController::StaticClass()))
        Item->SetOwningControllerForTemporaryItem((AFortPlayerController*)Inventory->Owner);

    Item->ItemEntry.ParentInventory = Inventory;
    Item->ItemEntry.LoadedAmmo = LoadedAmmo;
    Item->ItemEntry.PhantomReserveAmmo = PhantomReserveAmmo;

    if (SourceEntry)
        CopyWeaponModsFrom(Item->ItemEntry, *SourceEntry);

    if (ItemDefinition->IsA(UFortWeaponItemDefinition::StaticClass()))
        InitializeWeaponModSlots(Item->ItemEntry, (UFortWeaponItemDefinition*)ItemDefinition);

    if (StateValues.Num() > 0)
    {
        auto NewData = FMemory::Malloc(sizeof(FFortItemEntryStateValue) * StateValues.Num());
        memcpy(NewData, StateValues.Data, sizeof(FFortItemEntryStateValue) * StateValues.Num());
        Item->ItemEntry.StateValues.NumElements = StateValues.Num();
        Item->ItemEntry.StateValues.MaxElements = StateValues.Num();
        Item->ItemEntry.StateValues.Data = (FFortItemEntryStateValue*)NewData;
    }

    if (!IsValidGuid(Item->ItemEntry.ItemGuid))
    {
        CoCreateGuid((GUID*)&Item->ItemEntry.ItemGuid);

        if (!IsValidGuid(Item->ItemEntry.TrackerGuid))
            CoCreateGuid((GUID*)&Item->ItemEntry.TrackerGuid);
    }

    auto& ReplicatedEntries = Inventory->Inventory.ReplicatedEntries;
    ReplicatedEntries.Reserve(1);

    auto& ReplicatedEntry = *ConstructItemEntry(&ReplicatedEntries.Data[ReplicatedEntries.NumElements++]);
    AssignItemEntry(&ReplicatedEntry, &Item->ItemEntry);
    ReplicatedEntry.ParentInventory = Item->ItemEntry.ParentInventory;
    ReplicatedEntry.bIsReplicatedCopy = true;
    Inventory->Inventory.ItemInstances.Add(Item);

    if (bUpdateInventory)
    {
        Inventory->bRequiresLocalUpdate = true;
        Inventory->bRequiresSaving = true;

        Inventory->HandleInventoryLocalUpdate();

        ReplicatedEntry.bIsDirty = false;
        MarkItemDirty(Inventory->Inventory, ReplicatedEntry);
        Inventory->ForceNetUpdate();
        Item->ItemEntry.bIsDirty = true;
    }

    NotifyItemAdded(Item, Inventory);

    return Item;
}

UFortWorldItem* GiveItem(AFortInventory* Inventory, FFortItemEntry& Entry, int Count, bool bNotifyPlayer, bool bUpdateInventory)
{
    if (Count == -1)
        Count = Entry.Count;

    return GiveItem(Inventory, (UFortItemDefinition*)Entry.ItemDefinition, Count, Entry.LoadedAmmo, Entry.Level, bNotifyPlayer, bUpdateInventory, Entry.PhantomReserveAmmo, Entry.StateValues, &Entry);
}

static void SetRequiresUpdate(AFortInventory* Inventory)
{
    MarkArrayDirty(Inventory->Inventory);
    Inventory->bRequiresLocalUpdate = true;
    Inventory->bRequiresSaving = true;
    Inventory->HandleInventoryLocalUpdate();

    Inventory->ForceNetUpdate();
}

static void MarkReplicatedEntryDirty(AFortInventory* Inventory, FFortItemEntry& ReplicatedEntry)
{
    ReplicatedEntry.bIsDirty = false;
    MarkItemDirty(Inventory->Inventory, ReplicatedEntry);
    SetRequiresUpdate(Inventory);
}

void Update(AFortInventory* Inventory, FFortItemEntry* Entry)
{
    if (!Entry)
        return SetRequiresUpdate(Inventory);

    if (Entry->bIsReplicatedCopy)
        return MarkReplicatedEntryDirty(Inventory, *Entry);

    if (!IsValidGuid(Entry->ItemGuid))
        return;

    if (auto ReplicatedEntry = FindReplicatedEntry(Inventory, Entry->ItemGuid))
    {
        AssignItemEntry(ReplicatedEntry, Entry);
        MarkReplicatedEntryDirty(Inventory, *ReplicatedEntry);
    }
}

static void ClearAbilityHandle(UAbilitySystemComponent* AbilitySystemComponent, FGameplayAbilitySpecHandle& Handle)
{
    if (Handle.Handle != -1)
        AbilitySystemComponent->ClearAbility(Handle);

    Handle.Handle = -1;
}

void RemoveWeaponAbilities(AFortWeapon* Weapon)
{
    auto PlayerController = Weapon->Instigator ? (AFortPlayerControllerAthena*)Weapon->Instigator->Controller : nullptr;

    if (!PlayerController || !PlayerController->PlayerState || !PlayerController->PlayerState->IsA(AFortPlayerStateAthena::StaticClass()))
        return;

    auto AbilitySystemComponent = ((AFortPlayerStateAthena*)PlayerController->PlayerState)->AbilitySystemComponent;

    if (!AbilitySystemComponent)
        return;

    ClearAbilityHandle(AbilitySystemComponent, Weapon->PrimaryAbilitySpecHandle);
    ClearAbilityHandle(AbilitySystemComponent, Weapon->SecondaryAbilitySpecHandle);
    ClearAbilityHandle(AbilitySystemComponent, Weapon->ReloadAbilitySpecHandle);
    ClearAbilityHandle(AbilitySystemComponent, Weapon->ImpactAbilitySpecHandle);

    for (int i = 0; i < Weapon->EquippedAbilityHandles.Num(); i++)
    {
        if (Weapon->EquippedAbilityHandles[i].Handle != -1)
            AbilitySystemComponent->ClearAbility(Weapon->EquippedAbilityHandles[i]);
    }

    Weapon->EquippedAbilityHandles.Clear();

    if (Weapon->EquippedAbilitySetHandles.Num())
    {
        for (int i = 0; i < Weapon->EquippedAbilitySetHandles.Num(); i++)
            UFortKismetLibrary::UnequipFortAbilitySet(Weapon->EquippedAbilitySetHandles[i]);

        if (PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()))
            PlayerController->AppliedInGameModifierAbilitySetHandles.Reset();

        Weapon->EquippedAbilitySetHandles.Clear();
    }
}

void Remove(AFortInventory* Inventory, FGuid Guid)
{
    int32 ItemEntryIndex = -1;
    int32 ItemInstanceIndex = -1;

    for (int i = 0; i < Inventory->Inventory.ReplicatedEntries.Num(); i++)
    {
        if (Inventory->Inventory.ReplicatedEntries[i].ItemGuid == Guid)
        {
            ItemEntryIndex = i;
            break;
        }
    }

    for (int i = 0; i < Inventory->Inventory.ItemInstances.Num(); i++)
    {
        if (Inventory->Inventory.ItemInstances[i]->ItemEntry.ItemGuid == Guid)
        {
            ItemInstanceIndex = i;
            break;
        }
    }

    auto Instance = ItemInstanceIndex != -1 ? Inventory->Inventory.ItemInstances.Data[ItemInstanceIndex] : nullptr;

    if (ItemEntryIndex != -1)
    {
        auto& ReplicatedEntries = Inventory->Inventory.ReplicatedEntries;

        DestroyItemEntry(&ReplicatedEntries.Data[ItemEntryIndex]);
        memcpy((void*)&ReplicatedEntries.Data[ItemEntryIndex], (void*)&ReplicatedEntries.Data[ReplicatedEntries.Num() - 1], sizeof(FFortItemEntry));
        ReplicatedEntries.NumElements--;
    }

    if (ItemInstanceIndex != -1)
        Inventory->Inventory.ItemInstances.Remove(ItemInstanceIndex);

    Inventory->bRequiresLocalUpdate = true;
    Inventory->bRequiresSaving = true;

    Inventory->HandleInventoryLocalUpdate();

    MarkArrayDirty(Inventory->Inventory);
    Inventory->ForceNetUpdate();

    if (Instance && Instance->ItemEntry.ItemDefinition)
        NotifyItemRemoved(Instance, Inventory);
}

void UpdateItemCount(AFortInventory* Inventory, UFortWorldItem* Item, FFortItemEntry& ItemEntry)
{
    Item->ItemEntry.Count = ItemEntry.Count;
    UpdateEntry(Inventory, ItemEntry);
    Item->ItemEntry.bIsDirty = true;
}

void UpdateOrRemoveEntry(AFortInventory* Inventory, UFortWorldItem* Item, FFortItemEntry& Entry)
{
    if (Entry.Count <= 0)
    {
        Remove(Inventory, Entry.ItemGuid);
        return;
    }

    UpdateItemCount(Inventory, Item, Entry);
}

bool RemoveInventoryItem(AFortInventory* Inventory, FGuid& ItemGuid, int32 Count, bool bForceRemoval, bool bForcePersistWhenEmpty)
{
    if (!Inventory)
        return false;

    auto Item = FindItemInstance(Inventory, ItemGuid);
    auto ItemEntry = Item ? FindReplicatedEntry(Inventory, ItemGuid) : nullptr;

    if (!Item || !ItemEntry)
        return false;

    ItemEntry->Count -= (std::max)(Count, 0);

    if (bForceRemoval || Count < 0 || (ItemEntry->Count <= 0 && !bForcePersistWhenEmpty))
        Remove(Inventory, ItemGuid);
    else
        UpdateItemCount(Inventory, Item, *ItemEntry);

    return true;
}

FFortRangedWeaponStats* GetStats(const UFortWeaponItemDefinition* WeaponDefinition)
{
    if (!WeaponDefinition || !WeaponDefinition->WeaponStatHandle.DataTable)
        return nullptr;

    for (auto& Pair : WeaponDefinition->WeaponStatHandle.DataTable->RowMap)
    {
        if (WeaponDefinition->WeaponStatHandle.RowName == Pair.Key() && Pair.Value())
            return (FFortRangedWeaponStats*)Pair.Value();
    }

    return nullptr;
}

static const UFortWeaponItemDefinition* GetWeaponDefinition(const UFortItemDefinition* ItemDefinition)
{
    if (ItemDefinition->IsA(UFortGadgetItemDefinition::StaticClass()))
        return ((UFortGadgetItemDefinition*)ItemDefinition)->GetWeaponItemDefinition();

    return ItemDefinition->IsA(UFortWeaponItemDefinition::StaticClass()) ? (UFortWeaponItemDefinition*)ItemDefinition : nullptr;
}

FFortItemEntry* MakeItemEntry(const UFortItemDefinition* ItemDefinition, int32 Count, int32 Level)
{
    auto ItemEntry = (FFortItemEntry*)malloc(sizeof(FFortItemEntry));
    memset((void*)ItemEntry, 0, sizeof(FFortItemEntry));

    ItemEntry->MostRecentArrayReplicationKey = -1;
    ItemEntry->ReplicationID = -1;
    ItemEntry->ReplicationKey = -1;

    if (ItemDefinition->IsA(UFortWorldMultiItemDefinition::StaticClass()))
    {
        auto MultiItemDefinition = (UFortWorldMultiItemDefinition*)ItemDefinition;

        if (MultiItemDefinition->ItemInfos.Num() > 0)
        {
            if (auto Picked = MultiItemDefinition->ItemInfos[rand() % MultiItemDefinition->ItemInfos.Num()].ItemDefinition.Get())
                ItemDefinition = Picked;
        }
    }

    ItemEntry->ItemDefinition = (UFortItemDefinition*)ItemDefinition;
    ItemEntry->Count = Count;
    ItemEntry->Durability = 1.f;
    ItemEntry->GameplayAbilitySpecHandle.Handle = -1;
    ItemEntry->ParentInventory.ObjectIndex = -1;
    ItemEntry->Level = Level;

    if (auto WeaponDefinition = GetWeaponDefinition(ItemDefinition))
    {
        if (auto Stats = GetStats(WeaponDefinition))
        {
            ItemEntry->LoadedAmmo = Stats->ClipSize;

            if (WeaponDefinition->bUsesPhantomReserveAmmo)
                ItemEntry->PhantomReserveAmmo = (Stats->InitialClips - 1) * Stats->ClipSize;
        }
    }

    ItemEntry->PickupVariantIndex = -1;
    ItemEntry->ItemVariantDataMappingIndex = -1;
    ItemEntry->OrderIndex = -1;

    return ItemEntry;
}

bool IsPrimaryQuickbar(const UFortItemDefinition* ItemDefinition)
{
    switch (ItemDefinition->ItemType)
    {
    case EFortItemType::WeaponHarvest:
    case EFortItemType::WorldResource:
    case EFortItemType::Ammo:
    case EFortItemType::Trap:
    case EFortItemType::BuildingPiece:
    case EFortItemType::EditTool:
    case EFortItemType::Ingredient:
        return false;
    default:
        return true;
    }
}

bool TakesQuickbarSlot(const UFortItemDefinition* ItemDefinition)
{
    return IsPrimaryQuickbar(ItemDefinition) && ItemDefinition->IsInventorySizeLimited();
}

void UpdateEntry(AFortInventory* Inventory, FFortItemEntry& Entry)
{
    if (!Inventory)
        return;

    Update(Inventory, &Entry);
}

int32 AddItemCount(AFortInventory* Inventory, const UFortItemDefinition* ItemDefinition, int32 Count)
{
    if (!Inventory || !ItemDefinition || Count <= 0)
        return 0;

    auto MaxStack = ItemDefinition->GetMaxStackSize(nullptr);
    auto ItemEntry = FindReplicatedEntry(Inventory, ItemDefinition);

    if (!ItemEntry)
    {
        auto Given = MaxStack > 0 && Count > MaxStack ? MaxStack : Count;
        GiveItem(Inventory, ItemDefinition, Given);
        return Given;
    }

    auto NewCount = MaxStack > 0 && ItemEntry->Count + Count > MaxStack ? MaxStack : ItemEntry->Count + Count;
    auto Added = NewCount - ItemEntry->Count;

    if (Added <= 0)
        return 0;

    ItemEntry->Count = NewCount;

    if (auto Item = FindItemInstance(Inventory, ItemDefinition))
        Item->ItemEntry.Count = NewCount;

    UpdateEntry(Inventory, *ItemEntry);
    return Added;
}
