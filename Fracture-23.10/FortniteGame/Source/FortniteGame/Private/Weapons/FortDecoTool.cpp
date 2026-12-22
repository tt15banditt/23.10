#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Items/FortInventory.h"

INIT_POSTLOAD(AFortDecoTool);

static UFortDecoItemDefinition* GetDecoItemDefinition(AFortDecoTool* DecoTool, EBuildingAttachmentType InBuildingAttachmentType)
{
    auto ItemDefinition = (UFortDecoItemDefinition*)DecoTool->ItemDefinition;

    if (DecoTool->IsA(AFortDecoTool_ContextTrap::StaticClass()))
    {
        auto ContextTrapItemDefinition = ((AFortDecoTool_ContextTrap*)DecoTool)->ContextTrapItemDefinition;

        if (!ContextTrapItemDefinition)
            return ItemDefinition;

        switch ((int)InBuildingAttachmentType)
        {
        case 0:
        case 6:
            ItemDefinition = ContextTrapItemDefinition->FloorTrap;
            break;
        case 7:
        case 2:
            ItemDefinition = ContextTrapItemDefinition->CeilingTrap;
            break;
        case 1:
            ItemDefinition = ContextTrapItemDefinition->WallTrap;
            break;
        case 8:
            ItemDefinition = ContextTrapItemDefinition->StairTrap;
            break;
        }
    }

    return ItemDefinition;
}

static void (*ServerSpawnDecoOG)(UObject*, FFrame&, void*);

static void ServerSpawnDeco(UObject* Context, FFrame& Stack, void* Ret)
{
    FVector Location;
    FRotator Rotation;
    ABuildingSMActor* AttachedActor;
    EBuildingAttachmentType InBuildingAttachmentType;
    Stack.StepCompiledIn(&Location);
    Stack.StepCompiledIn(&Rotation);
    Stack.StepCompiledIn(&AttachedActor);
    Stack.StepCompiledIn(&InBuildingAttachmentType);
    Stack.IncrementCode();

    auto DecoTool = (AFortDecoTool*)Context;
    auto Pawn = (AFortPlayerPawnAthena*)DecoTool->Owner;

    if (!Pawn)
        return;

    auto PlayerController = (AFortPlayerControllerAthena*)Pawn->Controller;

    if (!PlayerController)
        return;

    auto ItemDefinition = GetDecoItemDefinition(DecoTool, InBuildingAttachmentType);

    if (!ItemDefinition)
        return;

    auto WorldInventory = PlayerController->WorldInventory;
    auto DecoItemDefinition = (UFortItemDefinition*)DecoTool->ItemDefinition;
    auto ItemEntry = FindReplicatedEntry(WorldInventory, DecoItemDefinition);
    auto CountBefore = ItemEntry ? ItemEntry->Count : 0;

    if constexpr (VFT::Pawn::DecoTool_SpawnDeco != 0)
    {
        auto VTable = static_cast<UObject*>(DecoTool)->VTable;

        if constexpr (VFT::Pawn::DecoTool_ShouldAllowServerSpawnDeco != 0)
        {
            auto ShouldAllowServerSpawnDeco = (bool (*)(AFortDecoTool*, FVector&, FRotator&, ABuildingSMActor*, EBuildingAttachmentType))VTable[VFT::Pawn::DecoTool_ShouldAllowServerSpawnDeco];

            if (!ShouldAllowServerSpawnDeco(DecoTool, Location, Rotation, AttachedActor, InBuildingAttachmentType))
                return;
        }

        auto SpawnDeco = (ABuildingSMActor* (*)(AFortDecoTool*, TSubclassOf<ABuildingSMActor>&, FVector&, FRotator&, ABuildingSMActor*, EBuildingAttachmentType, int))VTable[VFT::Pawn::DecoTool_SpawnDeco];

        TSubclassOf<ABuildingSMActor> DecoClass = ItemDefinition->BlueprintClass.Get();
        SpawnDeco(DecoTool, DecoClass, Location, Rotation, AttachedActor, InBuildingAttachmentType, 0);
    }
    else
    {
        // No SpawnDeco index for 23.10 yet: let the stock ServerSpawnDeco place it
        callOG(DecoTool, Stack.CurrentNativeFunction, ServerSpawnDeco, Location, Rotation, AttachedActor, InBuildingAttachmentType);
    }

    ItemEntry = FindReplicatedEntry(WorldInventory, DecoItemDefinition);

    if (!ItemEntry || ItemEntry->Count != CountBefore)
        return;

    ItemEntry->Count--;
    UpdateOrRemoveEntry(WorldInventory, FindItemInstance(WorldInventory, DecoItemDefinition), *ItemEntry);
}

static void ServerCreateBuildingAndSpawnDeco(UObject* Context, FFrame& Stack, void* Ret)
{
    // 23.10 sends the building rotation directly (32.11 sent an EFortCardinalDirection)
    FVector_NetQuantize10 BuildingLocation;
    FRotator BuildingRotation;
    FVector_NetQuantize10 Location;
    FRotator Rotation;
    EBuildingAttachmentType InBuildingAttachmentType;
    bool bSpawnDecoOnExtraPiece;
    FVector BuildingExtraPieceLocation;
    Stack.StepCompiledIn(&BuildingLocation);
    Stack.StepCompiledIn(&BuildingRotation);
    Stack.StepCompiledIn(&Location);
    Stack.StepCompiledIn(&Rotation);
    Stack.StepCompiledIn(&InBuildingAttachmentType);
    Stack.StepCompiledIn(&bSpawnDecoOnExtraPiece);
    Stack.StepCompiledIn(&BuildingExtraPieceLocation);
    Stack.IncrementCode();

    auto DecoTool = (AFortDecoTool*)Context;
    auto Pawn = (AFortPlayerPawnAthena*)DecoTool->Owner;

    if (!Pawn)
        return;

    auto PlayerController = (AFortPlayerControllerAthena*)Pawn->Controller;

    if (!PlayerController)
        return;

    auto ItemDefinition = GetDecoItemDefinition(DecoTool, InBuildingAttachmentType);

    if (!ItemDefinition)
        return;

    auto GameState = (AFortGameStateAthena*)UWorld::GetWorld()->GameState;
    UClass* BuildingClass = nullptr;
    EFortResourceType ResourceType = PlayerController->CurrentResourceType;

    if (ItemDefinition->AutoCreateAttachmentBuildingResourceType != EFortResourceType::None)
        ResourceType = ItemDefinition->AutoCreateAttachmentBuildingResourceType;

    auto BuildingType = (uint8)InBuildingAttachmentType <= 7 && ((0xC5 >> (uint8)InBuildingAttachmentType) & 1) ? 1 : ((uint8)InBuildingAttachmentType == 1 ? 0 : 12);

    for (auto& ShapePtr : ItemDefinition->AutoCreateAttachmentBuildingShapes)
    {
        auto Shape = ShapePtr.Get();

        for (auto& Class : GameState->AllPlayerBuildableClasses)
        {
            auto Default = Class ? (ABuildingSMActor*)((UClass*)Class)->ClassDefaultObject : nullptr;

            // 23.10 keeps EditModePatternData on the actor (no sparse class data)
            if (Default && Default->ResourceType == ResourceType && (uint8)Default->BuildingType == BuildingType && Default->EditModePatternData == Shape)
            {
                BuildingClass = Class;
                break;
            }
        }

        if (BuildingClass)
            break;
    }

    if (!BuildingClass)
        return;

    FBuildingClassData BuildingClassData{};
    BuildingClassData.BuildingClass = BuildingClass;
    BuildingClassData.PreviousBuildingLevel = -1;
    BuildingClassData.UpgradeLevel = 0;

    static auto CanAffordToPlaceBuildableClass = NativeFn<bool (*)(AFortPlayerControllerAthena*, FBuildingClassData)>(Native::Pawn::CanAffordToPlaceBuildableClass);

    if (CanAffordToPlaceBuildableClass && !CanAffordToPlaceBuildableClass(PlayerController, BuildingClassData))
        return;

    static auto CantBuild = NativeFn<__int64 (*)(UWorld*, TSubclassOf<ABuildingActor>&, FVector, FRotator, bool, TArray<ABuildingSMActor*>*, char*)>(Native::Pawn::CantBuild);

    if (CantBuild)
    {
        TArray<ABuildingSMActor*> RemoveBuildings;
        char CantBuildReason;

        if (CantBuild(UWorld::GetWorld(), BuildingClassData.BuildingClass, BuildingLocation, BuildingRotation, false, &RemoveBuildings, &CantBuildReason))
        {
            RemoveBuildings.Free();
            return;
        }

        for (auto& RemoveBuilding : RemoveBuildings)
            RemoveBuilding->K2_DestroyActor();

        RemoveBuildings.Free();
    }

    auto Building = SpawnActorUnfinished<ABuildingSMActor>(BuildingClass, BuildingLocation, BuildingRotation, PlayerController);

    if (!Building)
        return;

    Building->InitializeKismetSpawnedBuildingActor(Building, PlayerController, true, nullptr);
    FinishSpawnActor(Building, BuildingLocation, BuildingRotation);

    Building->bPlayerPlaced = true;
    Building->Team = (EFortTeam)((AFortPlayerStateAthena*)PlayerController->PlayerState)->TeamIndex;
    Building->TeamIndex = (uint8)Building->Team;

    if (!PlayerController->bBuildFree)
    {
        static auto PayBuildableClassPlacementCost = NativeFn<int (*)(AFortPlayerControllerAthena*, FBuildingClassData)>(Native::Pawn::PayBuildableClassPlacementCost);

        if (PayBuildableClassPlacementCost)
            PayBuildableClassPlacementCost(PlayerController, BuildingClassData);
    }

    DecoTool->ServerSpawnDeco(Location, Rotation, Building, InBuildingAttachmentType);
}

void AFortDecoTool__PostLoad()
{
    ExecHook(AFortDecoTool::StaticClass()->GetFunction(FName(L"ServerSpawnDeco")), ServerSpawnDeco, ServerSpawnDecoOG);
    ExecHook(AFortDecoTool::StaticClass()->GetFunction(FName(L"ServerCreateBuildingAndSpawnDeco")), ServerCreateBuildingAndSpawnDeco);
}
