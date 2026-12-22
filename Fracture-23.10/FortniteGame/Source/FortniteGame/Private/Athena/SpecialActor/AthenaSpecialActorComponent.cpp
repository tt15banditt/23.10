#include "pch.h"
#include "Shared.h"

INIT_MODULE(UAthenaSpecialActorComponent);

// 32.11 layout; must be checked against 23.10 before the natives below are set
struct FSpecialActorData
{
    AActor* SpecialActor;
    FName SpecialActorID;
    FGameplayTag CategoryTag;
    APlayerState* PlayerState;
    float ReplicationInterval;
    float ReplicationIntervalDeviation;
    FSlateBrush MinimapIconBrush;
    FVector2D MinimapScale;
    FSlateBrush FullScreenMapIconBrush;
    FVector2D FullScreenMapScale;
    FSlateBrush CompassIconBrush;
    FVector2D CompassScale;
    bool bDrawCompassIcon;
    bool bDrawCompassDistanceText;
    bool bDrawRotated;
    float YawOffset;
    uint8 RenderOnMapDuringPhases;
    bool bReplicateHealth;
    bool bReplicateShield;
    FText DisplayName;
    float RenderDistance;
    EFortMinimapLayer DrawLayer;
    FGameplayTagContainer RenderTags;
    FElevationArrowData ElevationArrowData;
    TArray<FSpecialActorSingleStatData> TrackedStats;
    int32 Priority;
};

static void RegisterSpecialActor(UAthenaSpecialActorComponent* Component)
{
    static auto ConstructSpecialActorData = NativeFn<FSpecialActorData* (*)(FSpecialActorData*)>(Native::GameMode::ConstructSpecialActorData);
    static auto DestroySpecialActorData = NativeFn<void (*)(FSpecialActorData*)>(Native::GameMode::DestroySpecialActorData);
    static auto CopySlateBrush = NativeFn<FSlateBrush* (*)(FSlateBrush*, const FSlateBrush*)>(Native::GameMode::CopySlateBrush);
    static auto CopyGameplayTagContainer = NativeFn<FGameplayTagContainer* (*)(FGameplayTagContainer*, const FGameplayTagContainer*)>(Native::GameMode::CopyGameplayTagContainer);
    static auto AddActorToReplicationList = NativeFn<int32 (*)(AFortSpecialActorReplicationInfo*, FSpecialActorData*)>(Native::GameMode::AddActorToReplicationList);

    if (!ConstructSpecialActorData || !DestroySpecialActorData || !CopySlateBrush || !CopyGameplayTagContainer || !AddActorToReplicationList)
        return;

    auto Owner = Component->GetOwner();
    auto World = UWorld::GetWorld();
    auto GameState = World && World->GameState && World->GameState->IsA(AFortGameStateAthena::StaticClass()) ? (AFortGameStateAthena*)World->GameState : nullptr;

    if (!Owner || Owner->Role != ENetRole::ROLE_Authority || Component->SpecialActorTag.TagName.IsNone() || !GameState || !GameState->SpecialActorData)
        return;

    auto TagName = Component->SpecialActorTag.TagName.GetRawString();
    auto OwnerName = Owner->Name.GetRawString();
    auto SpecialActorID = std::wstring(TagName.begin(), TagName.end()) + L"_" + std::wstring(OwnerName.begin(), OwnerName.end());

    FSpecialActorData Data;
    ConstructSpecialActorData(&Data);

    Data.SpecialActor = Owner;
    Data.SpecialActorID = FName(SpecialActorID.c_str());
    Data.CategoryTag = Component->SpecialActorTag;
    CopySlateBrush(&Data.MinimapIconBrush, &Component->SpecialActorMinimapIconBrush);
    Data.MinimapScale = Component->SpecialActorMinimapIconScale;
    CopySlateBrush(&Data.FullScreenMapIconBrush, &Component->SpecialActorFullScreenMapIconBrush);
    Data.FullScreenMapScale = Component->SpecialActorFullScreenMapIconScale;
    CopySlateBrush(&Data.CompassIconBrush, &Component->SpecialActorCompassIconBrush);
    Data.CompassScale = Component->SpecialActorCompassIconScale;
    Data.bDrawCompassIcon = Component->bUseCompassIcon;
    Data.bDrawCompassDistanceText = Component->bDrawCompassDistanceText;
    Data.RenderOnMapDuringPhases = Component->RenderOnMapDuringPhases;
    Data.RenderDistance = Component->RenderDistance.Evaluate();
    CopyGameplayTagContainer(&Data.RenderTags, &Component->RenderTags);
    Data.ElevationArrowData = Component->ElevationArrowData;

    if (AddActorToReplicationList(GameState->SpecialActorData, &Data) != -1)
        Component->SpecialActorID = Data.SpecialActorID;

    DestroySpecialActorData(&Data);
}

static void UnregisterSpecialActor(UAthenaSpecialActorComponent* Component)
{
    static auto RemoveActorFromReplicationList = NativeFn<void (*)(AFortSpecialActorReplicationInfo*, FName)>(Native::GameMode::RemoveActorFromReplicationList);

    if (Component->SpecialActorID.IsNone())
        return;

    auto World = UWorld::GetWorld();
    auto GameState = World && World->GameState && World->GameState->IsA(AFortGameStateAthena::StaticClass()) ? (AFortGameStateAthena*)World->GameState : nullptr;

    if (GameState && GameState->SpecialActorData && RemoveActorFromReplicationList)
        RemoveActorFromReplicationList(GameState->SpecialActorData, Component->SpecialActorID);

    Component->SpecialActorID = FName();
}

static void (*ActivateOG)(UAthenaSpecialActorComponent*, bool);
static void Activate(UAthenaSpecialActorComponent* Component, bool bReset)
{
    ActivateOG(Component, bReset);

    if (Component->bIsActive)
        RegisterSpecialActor(Component);
}

static void (*DeactivateOG)(UAthenaSpecialActorComponent*);
static void Deactivate(UAthenaSpecialActorComponent* Component)
{
    DeactivateOG(Component);

    if (!Component->bIsActive)
        UnregisterSpecialActor(Component);
}

static void (*OnUnregisterOG)(UAthenaSpecialActorComponent*);
static void OnUnregister(UAthenaSpecialActorComponent* Component)
{
    UnregisterSpecialActor(Component);
    OnUnregisterOG(Component);
}

void UAthenaSpecialActorComponent__Init()
{
    Hook<UAthenaSpecialActorComponent>(VFT::GameMode::SpecialActor_Activate, Activate, ActivateOG);
    Hook<UAthenaSpecialActorComponent>(VFT::GameMode::SpecialActor_Deactivate, Deactivate, DeactivateOG);
    Hook<UAthenaSpecialActorComponent>(VFT::GameMode::SpecialActor_OnUnregister, OnUnregister, OnUnregisterOG);
}
