#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Plugins/GameFeatures/VictoryCrownsGameplay/Source/VictoryCrownsRuntime/Public/FortControllerComponent_VictoryCrowns.h"
#include "Engine/Source/Runtime/Engine/Public/TimerManager.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"
#include "FortniteGame/Source/FortniteGame/Public/Quests/FortQuestManager.h"
#include "SDK/SDK/VictoryCrownsRuntime_structs.hpp"

INIT_POSTLOAD(UFortControllerComponent_VictoryCrowns);

static std::unordered_map<UFortControllerComponent_VictoryCrowns*, uint64> GrantCrownTimers;

static UFortControllerComponent_VictoryCrowns* GetVictoryCrownsComponent(AActor* PlayerController)
{
    return (UFortControllerComponent_VictoryCrowns*)PlayerController->GetComponentByClass(UFortControllerComponent_VictoryCrowns::StaticClass());
}

static UFortPlaylistAthena* GetCurrentPlaylistData()
{
    auto GameState = (AFortGameStateAthena*)UWorld::GetWorld()->GameState;

    return GameState ? GameState->CurrentPlaylistInfo.BasePlaylist : nullptr;
}

static bool CurrentPlaylistSupportsVictoryCrowns(UFortControllerComponent_VictoryCrowns* Component)
{
    static auto CurrentPlaylistSupportsVictoryCrownsInternal = NativeFn<bool (*)(void*)>(Native::Quests::CurrentPlaylistSupportsVictoryCrowns);

    if constexpr (Member::Quests::VictoryCrowns_PlaylistSupport != 0)
    {
        if (CurrentPlaylistSupportsVictoryCrownsInternal)
            return CurrentPlaylistSupportsVictoryCrownsInternal((uint8*)Component + Member::Quests::VictoryCrowns_PlaylistSupport);
    }

    auto Playlist = GetCurrentPlaylistData();

    return Playlist && Component->VictoryCrownPlaylistData && UDataTableFunctionLibrary::DoesDataTableRowExist(Component->VictoryCrownPlaylistData, Playlist->PlaylistName);
}

static FVictoryCrownPlaylistData* FindRow(UDataTable* Table, FName RowName)
{
    if (!Table)
        return nullptr;

    for (auto& Pair : Table->RowMap)
    {
        if (Pair.Key() == RowName)
            return (FVictoryCrownPlaylistData*)Pair.Value();
    }

    return nullptr;
}

static void GrantCrown(AFortPlayerController* PlayerController)
{
    auto Component = GetVictoryCrownsComponent(PlayerController);
    auto WorldInventory = (AFortInventory*)PlayerController->WorldInventory;
    auto Crown = Component ? Component->CrownInventoryItemClass.Get() : nullptr;

    if (!Crown || !WorldInventory || Component->IsCrownInPlayerInventory())
        return;

    GiveItem(WorldInventory, Crown, 1);
}

static void (*BeginPlayOG)(UFortControllerComponent_VictoryCrowns*);
static void BeginPlay(UFortControllerComponent_VictoryCrowns* Component)
{
    BeginPlayOG(Component);

    auto Owner = Component->GetOwner();

    if (!Owner || !Owner->IsA(AFortPlayerControllerAthena::StaticClass()))
        return;

    auto PlayerController = (AFortPlayerControllerAthena*)Owner;

    PlayerController->OnPossessedPawnChanged.Bind(Component, FName(L"HandlePawnChanged"));

    if (auto AircraftComponent = PlayerController->GetAircraftComponent())
    {
        AircraftComponent->OnEnterAircraftEvent.Bind(Component, FName(L"HandleEnterAircraft"));
        AircraftComponent->OnExitAircraftEvent.Bind(Component, FName(L"HandleExitAircraft"));
    }

    if (auto GameStateComponent = UWorld::GetWorld()->GameState->GetComponentByClass(UFortGameStateComponent_VictoryCrowns::StaticClass()))
        Component->OnVictoryCrownStatusChanged.Bind(GameStateComponent, FName(L"HandleCrownStatusChanged"));

    if (PlayerController->AthenaProfile)
        Component->OnAthenaProfileInitialized();
    else
        PlayerController->OnMcpProfilesInitializedEvent.Bind(Component, FName(L"OnAthenaProfileInitialized"));
}

static void (*CacheAccountItemDataOG)(UObject*, FFrame&, void*);
static void CacheAccountItemData(UObject* Context, FFrame& Stack, void* Ret)
{
    static auto GetSingleItemInstanceByTemplate = NativeFn<UFortVictoryCrownAccountItem* (*)(UFortMcpProfile*, const void*)>(Native::Quests::GetSingleItemInstanceByTemplate);

    CacheAccountItemDataOG(Context, Stack, Ret);

    auto Component = (UFortControllerComponent_VictoryCrowns*)Context;
    auto Owner = Component->GetOwner();
    auto Profile = Owner && Owner->IsA(AFortPlayerControllerAthena::StaticClass()) ? ((AFortPlayerControllerAthena*)Owner)->AthenaProfile : nullptr;

    if (!ReadGlobal<bool>(Native::Quests::VictoryCrowns_CacheAccountDataEnabled, true) || !Profile || !Component->VictoryCrownAccountItemDefinition || !GetSingleItemInstanceByTemplate)
        return;

    // 23.10 has no GetTemplateId UFunction; the MCP template id is "<PrimaryAssetType>:<PrimaryAssetName>".
    auto AssetId = UKismetSystemLibrary::GetPrimaryAssetIdFromObject(Component->VictoryCrownAccountItemDefinition);
    auto RawTemplateId = AssetId.PrimaryAssetType.Name.ToString() + ":" + AssetId.PrimaryAssetName.ToString();
    auto TemplateId = std::wstring(RawTemplateId.begin(), RawTemplateId.end());

    alignas(16) struct { const wchar_t* Data; int32 Len; } TemplateIdView{ TemplateId.c_str(), (int32)TemplateId.size() };
    auto Item = !AssetId.PrimaryAssetName.IsNone() ? GetSingleItemInstanceByTemplate(Profile, &TemplateIdView) : nullptr;

    if (!Item)
        return;

    Component->VictoryCrownAccountData = Item->victory_crown_account_data;
    Component->VictoryCrownAccountData.data_is_valid_for_mcp = true;
}

static void (*OnAthenaProfileInitializedOG)(UObject*, FFrame&, void*);
static void OnAthenaProfileInitialized(UObject* Context, FFrame& Stack, void* Ret)
{
    OnAthenaProfileInitializedOG(Context, Stack, Ret);

    auto Component = (UFortControllerComponent_VictoryCrowns*)Context;
    auto Owner = Component->GetOwner();

    if (!Owner || !Owner->IsA(AFortPlayerControllerAthena::StaticClass()))
        return;

    Component->CacheAccountItemData();

    if (!Component->VictoryCrownAccountData.has_victory_crown || !ReadGlobal<bool>(Native::Quests::VictoryCrowns_InitialGrantEnabled, true) || !CurrentPlaylistSupportsVictoryCrowns(Component))
        return;

    SetActorTimer(Owner, (void*)GrantCrown, GrantCrownTimers[Component], UFortScalableFloatUtils::GetValueAtLevelWithContext(Component, Component->InitialGrantDelay, 0.f));
}

static void (*HandleExitAircraftOG)(UObject*, FFrame&, void*);
static void HandleExitAircraft(UObject* Context, FFrame& Stack, void* Ret)
{
    auto Component = (UFortControllerComponent_VictoryCrowns*)Context;
    auto ExitingController = *(AController**)Stack.Locals;
    bool bGrantOnExit = Component->VictoryCrownAccountData.has_victory_crown;

    if constexpr (Member::Quests::VictoryCrowns_bGrantOnExitAircraft != 0)
        bGrantOnExit = *(bool*)(uint64(Component) + Member::Quests::VictoryCrowns_bGrantOnExitAircraft);

    auto bGrantCrown = bGrantOnExit && ExitingController && ExitingController->IsA(AFortPlayerController::StaticClass());

    HandleExitAircraftOG(Context, Stack, Ret);

    if (bGrantCrown)
        GrantCrown((AFortPlayerController*)ExitingController);
}

void GrantVictoryCrownAwards(AFortPlayerControllerAthena* PlayerController)
{
    auto Component = GetVictoryCrownsComponent(PlayerController);
    auto PlayerState = (AFortPlayerStateAthena*)PlayerController->PlayerState;
    auto Playlist = GetCurrentPlaylistData();

    if (!ReadGlobal<bool>(Native::Quests::VictoryCrowns_AwardsEnabled, true) || !Component || Component->bWonCrownInMatch || !PlayerState || !Playlist || !CurrentPlaylistSupportsVictoryCrowns(Component))
        return;

    auto Row = FindRow(Component->VictoryCrownPlaylistData, Playlist->PlaylistName);
    auto& AccountData = Component->VictoryCrownAccountData;

    AccountData.has_victory_crown = Row && PlayerState->Place > 0 && PlayerState->Place <= Row->MaxRankingForCrownAward;

    if (AccountData.has_victory_crown)
    {
        AccountData.total_victory_crowns_bestowed_count++;
        Component->bWonCrownInMatch = true;
        Component->OnRep_WonCrownInMatch();

        if (Component->IsCrownInPlayerInventory())
        {
            AccountData.total_royal_royales_achieved_count++;
            Component->bWonRoyalRoyale = true;
            Component->OnRep_WonRoyalRoyale();

            if (auto PlayerStateComponent = (UFortPlayerStateComponent_VictoryCrowns*)PlayerState->GetComponentByClass(UFortPlayerStateComponent_VictoryCrowns::StaticClass()))
                PlayerStateComponent->bHasWonRoyalRoyale = true;

            SendStatEvent(PlayerController->GetQuestManager(ESubGame::Athena), PlayerController, EFortQuestObjectiveStatEvent::ComplexCustom, 1, true, nullptr, FGameplayTagContainer(), Component->SourceTagsForRoyalRoyale);

            auto ExternalEmote = (UFortControllerComponent_ExternalEmote*)PlayerController->GetComponentByClass(UFortControllerComponent_ExternalEmote::StaticClass());

            if (ReadGlobal<bool>(Native::Quests::VictoryCrowns_RoyalRoyaleEmoteEnabled, true) && ExternalEmote)
            {
                FEmoteActionBinding Emote{};
                Emote.EmoteId = UKismetSystemLibrary::GetPrimaryAssetIdFromSoftObjectReference(*(TSoftObjectPtr<UObject>*)&Component->RoyalRoyaleEmoteItemDefinition);

                if (!Emote.EmoteId.PrimaryAssetName.IsNone())
                    ExternalEmote->UncategorizedEmotes.Add(Emote);
            }
        }
    }
}

void UFortControllerComponent_VictoryCrowns__PostLoad()
{
    Hook<UFortControllerComponent_VictoryCrowns>(VFT::Quests::VictoryCrowns_BeginPlay, BeginPlay, BeginPlayOG);
    ExecHook(FindFunction(UFortControllerComponent_VictoryCrowns::StaticClass(), "CacheAccountItemData"), CacheAccountItemData, CacheAccountItemDataOG);
    ExecHook(FindFunction(UFortControllerComponent_VictoryCrowns::StaticClass(), "OnAthenaProfileInitialized"), OnAthenaProfileInitialized, OnAthenaProfileInitializedOG);
    ExecHook(FindFunction(UFortControllerComponent_VictoryCrowns::StaticClass(), "HandleExitAircraft"), HandleExitAircraft, HandleExitAircraftOG);
}
