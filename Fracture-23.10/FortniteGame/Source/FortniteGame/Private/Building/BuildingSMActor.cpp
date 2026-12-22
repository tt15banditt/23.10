#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortPickup.h"

INIT_POSTLOAD(ABuildingSMActor);

static std::optional<UCurveTable*> ResourceRates;

static void GiveHarvestedResources(ABuildingSMActor* Actor, float Damage, AController* InstigatedBy, AActor* DamageCauser)
{
    auto GameState = (AFortGameStateAthena*)UWorld::GetWorld()->GameState;
    auto Controller = InstigatedBy && InstigatedBy->IsA(AFortPlayerControllerAthena::StaticClass()) ? (AFortPlayerControllerAthena*)InstigatedBy : nullptr;
    auto BotController = InstigatedBy && InstigatedBy->IsA(AFortAthenaAIBotController::StaticClass()) ? (AFortAthenaAIBotController*)InstigatedBy : nullptr;

    if ((!Controller && !BotController) || !Actor || !Actor->IsA(ABuildingSMActor::StaticClass()) || Actor->bPlayerPlaced || Actor->GetHealth() == 1)
        return;

    auto Inventory = Controller ? Controller->WorldInventory : BotController->Inventory;
    auto InstigatorPawn = Controller ? Controller->MyFortPawn : (AFortPawn*)BotController->Pawn;

    if (!Inventory || !DamageCauser || !DamageCauser->IsA(AFortWeapon::StaticClass()) || !((AFortWeapon*)DamageCauser)->WeaponData || !((AFortWeapon*)DamageCauser)->WeaponData->IsA(UFortWeaponMeleeItemDefinition::StaticClass()))
        return;

    auto Resource = UFortKismetLibrary::K2_GetResourceItemDefinition(Actor->ResourceType);

    if (!Resource)
        return;

    auto MaxMat = Resource->GetMaxStackSize(nullptr);

    if (!ResourceRates)
    {
        auto Playlist = GameState->CurrentPlaylistInfo.BasePlaylist;
        ResourceRates = Playlist ? Playlist->ResourceRates.Get() : nullptr;
    }

    if (!*ResourceRates)
        ResourceRates = FindObject<UCurveTable>(L"/Game/Athena/Balance/DataTables/AthenaResourceRates.AthenaResourceRates");

    // 23.10: BuildingResourceAmountOverride is a plain ABuildingSMActor member, no sparse class data
    int ResCount = 0;
    auto& BuildingResourceAmountOverride = Actor->BuildingResourceAmountOverride;

    if (!BuildingResourceAmountOverride.RowName.IsNone() && *ResourceRates && Damage > 0.f)
    {
        float Out = 0.f;
        UDataTableFunctionLibrary::EvaluateCurveTableRow(*ResourceRates, BuildingResourceAmountOverride.RowName, 0.f, nullptr, &Out, FString());

        float RC = Out / (Actor->GetMaxHealth() / Damage);

        ResCount = (int)round(RC);
    }

    if (ResCount > 0)
    {
        auto Item = FindItemInstance(Inventory, Resource);
        auto ItemEntry = FindReplicatedEntry(Inventory, Resource);

        if (Item && ItemEntry)
        {
            ItemEntry->Count += ResCount;
            if (ItemEntry->Count > MaxMat)
            {
                SpawnPickup(InstigatedBy->Pawn->K2_GetActorLocation(), (UFortItemDefinition*)Item->ItemEntry.ItemDefinition, ItemEntry->Count - MaxMat, 0, EFortPickupSourceTypeFlag::Tossed,
                            EFortPickupSpawnSource::Unset, InstigatorPawn);
                ItemEntry->Count = MaxMat;
            }

            for (auto& StateValue : ItemEntry->StateValues)
            {
                if (StateValue.StateType != EFortItemEntryState::ShouldShowItemToast)
                    continue;

                StateValue.IntValue = 0;
                break;
            }

            Item->ItemEntry.Count = ItemEntry->Count;
            UpdateEntry(Inventory, *ItemEntry);
            Item->ItemEntry.bIsDirty = true;
        }
        else
        {
            if (ResCount > MaxMat)
            {
                SpawnPickup(InstigatedBy->Pawn->K2_GetActorLocation(), Resource, ResCount - MaxMat, 0, EFortPickupSourceTypeFlag::Tossed, EFortPickupSpawnSource::Unset, InstigatorPawn);
                ResCount = MaxMat;
            }

            GiveItem(Inventory, Resource, ResCount, 0, 0, false);
        }
    }

    if (ResCount > 0 && Controller)
        Controller->ClientReportDamagedResourceBuilding(Actor, Actor->ResourceType, ResCount, Actor->GetHealth() - Damage <= 0, Damage == 100.f);

    Actor->ForceNetUpdate();
}

// 23.10 compiles the OnDamageServer event thunk twice (0x8329FF0 and 0x1BDB45C, reached from two different damage virtuals). Both are hooked;
// should one hit ever pass through both, it pays out once.
static void GiveHarvestedResourcesOnce(ABuildingSMActor* Actor, float Damage, AController* InstigatedBy, AActor* DamageCauser)
{
    static ABuildingSMActor* LastActor = nullptr;
    static AActor* LastCauser = nullptr;
    static float LastDamage = 0.f;
    static double LastTime = -1.0;

    auto Time = double(UGameplayStatics::GetTimeSeconds(UWorld::GetWorld()));

    if (Actor == LastActor && DamageCauser == LastCauser && Damage == LastDamage && Time == LastTime)
        return;

    LastActor = Actor;
    LastCauser = DamageCauser;
    LastDamage = Damage;
    LastTime = Time;

    GiveHarvestedResources(Actor, Damage, InstigatedBy, DamageCauser);
}

static void (*OnDamageServerOG)(ABuildingSMActor*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&);
static void OnDamageServer(ABuildingSMActor* Actor, float Damage, const FGameplayTagContainer& DamageTags, const FVector& Momentum, const FHitResult& HitInfo, AController* InstigatedBy, AActor* DamageCauser,
                           const FGameplayEffectContextHandle& EffectContext)
{
    GiveHarvestedResourcesOnce(Actor, Damage, InstigatedBy, DamageCauser);

    return OnDamageServerOG(Actor, Damage, DamageTags, Momentum, HitInfo, InstigatedBy, DamageCauser, EffectContext);
}

static void (*OnDamageServerAltOG)(ABuildingSMActor*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&);
static void OnDamageServerAlt(ABuildingSMActor* Actor, float Damage, const FGameplayTagContainer& DamageTags, const FVector& Momentum, const FHitResult& HitInfo, AController* InstigatedBy, AActor* DamageCauser,
                              const FGameplayEffectContextHandle& EffectContext)
{
    GiveHarvestedResourcesOnce(Actor, Damage, InstigatedBy, DamageCauser);

    return OnDamageServerAltOG(Actor, Damage, DamageTags, Momentum, HitInfo, InstigatedBy, DamageCauser, EffectContext);
}

// 23.10 fallback without the native: OnDamageServer is a BlueprintEvent the native damage path fires through ProcessEvent
struct FOnDamageServerParams // Params::BuildingActor_OnDamageServer (23.10)
{
    float Damage;
    uint8 Pad_4[0x4];
    FGameplayTagContainer DamageTags;
    FVector Momentum;
    FHitResult HitInfo;
    AController* InstigatedBy;
    AActor* DamageCauser;
    FGameplayEffectContextHandle EffectContext;
};
static_assert(offsetof(FOnDamageServerParams, InstigatedBy) == 0x120 && offsetof(FOnDamageServerParams, DamageCauser) == 0x128);

static std::unordered_map<UFunction*, void (*)(UObject*, FFrame&, void*)> OnDamageServerEventOGs;
static int32 OnDamageServerEventDepth = 0;

static void OnDamageServerEvent(UObject* Context, FFrame& Stack, void* Ret)
{
    auto OG = OnDamageServerEventOGs.contains(Stack.Node) ? OnDamageServerEventOGs[Stack.Node] : nullptr;
    auto Params = (FOnDamageServerParams*)Stack.Locals;

    if (OnDamageServerEventDepth++ == 0 && Params && Context && Context->IsA(ABuildingSMActor::StaticClass()))
        GiveHarvestedResources((ABuildingSMActor*)Context, Params->Damage, Params->InstigatedBy, Params->DamageCauser);

    if (OG)
        OG(Context, Stack, Ret);

    OnDamageServerEventDepth--;
}

static void HookOnDamageServerEvents()
{
    static auto OnDamageServerName = FName(L"OnDamageServer");

    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Object = UObject::GObjects->GetByIndex(i);

        if (!Object || !Object->IsA(UFunction::StaticClass()) || Object->Name != OnDamageServerName || !Object->Outer || !Object->Outer->IsA(UClass::StaticClass()))
            continue;

        bool bIsBuildingActor = false;

        for (auto Struct = (UStruct*)Object->Outer; Struct && !bIsBuildingActor; Struct = Struct->SuperStruct)
            bIsBuildingActor = Struct == ABuildingActor::StaticClass();

        auto Function = (UFunction*)Object;

        if (!bIsBuildingActor || OnDamageServerEventOGs.contains(Function) || Function->ExecFunction == (UFunction::FNativeFuncPtr)OnDamageServerEvent)
            continue;

        void (*OG)(UObject*, FFrame&, void*) = nullptr;
        ExecHook(Function, OnDamageServerEvent, OG);
        OnDamageServerEventOGs[Function] = OG;
    }

    printf("[Fracture] BuildingSMActor: OnDamageServer event hooked on %zu functions\n", OnDamageServerEventOGs.size());
}

void ABuildingSMActor__PostLoad()
{
    Hook(ImageBase + Native::World::SMActorOnDamageServer, OnDamageServer, OnDamageServerOG);
    Hook(ImageBase + Native::World::SMActorOnDamageServerAlt, OnDamageServerAlt, OnDamageServerAltOG);

    if constexpr (Native::World::SMActorOnDamageServer == 0)
        HookOnDamageServerEvents();
}
