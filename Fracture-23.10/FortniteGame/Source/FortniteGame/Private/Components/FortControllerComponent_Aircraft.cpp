#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/FortAthenaAIBotController.h"
#include "FortniteGame/Source/FortniteGame/Public/Athena/FortPlayerControllerAthena.h"

INIT_POSTLOAD(UFortControllerComponent_Aircraft);

static void (*EnterAircraftOG)(UFortControllerComponent_Aircraft*, AActor*);
static void EnterAircraft(UFortControllerComponent_Aircraft* AircraftComponent, AActor* Aircraft)
{
    auto PlayerController = AircraftComponent->GetOwner();

    if (!PlayerController || !PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()))
        return EnterAircraftOG(AircraftComponent, Aircraft);

    if (auto WorldInventory = ((AFortPlayerControllerAthena*)PlayerController)->WorldInventory)
        RemoveDroppableEntries(WorldInventory);

    EnterAircraftOG(AircraftComponent, Aircraft);
}

// 23.10: ExecHook on the ServerAttemptAircraftJump UFunction instead of the 32.11 vtable slot 0xAA; it catches the client RPC and Phoebe's ProcessEvent call alike
static void (*ServerAttemptAircraftJumpOG)(UObject*, FFrame&, void*);
static void ServerAttemptAircraftJump(UObject* Context, FFrame& Stack, void* Ret)
{
    static auto KickFromAircraft = NativeFn<void (*)(UFortControllerComponent_Aircraft*)>(Native::FortniteAI::AircraftComponent_KickFromAircraft);

    auto AircraftComponent = (UFortControllerComponent_Aircraft*)Context;
    auto PlayerController = (AFortPlayerControllerAthena*)AircraftComponent->GetOwner();

    FRotator ClientRotationTemp{};
    auto& ClientRotation = Stack.StepCompiledInRef(&ClientRotationTemp);
    Stack.IncrementCode();

    // Bots: ServerAttemptAircraftJump_Implementation is a bare ret in the 23.10 client build (vtable slot 0xA2), so the
    // native exec did nothing and bots stayed on the bus. KickFromAircraft is real code and drops a bot controller out.
    if (!PlayerController || !PlayerController->IsA(AFortPlayerControllerAthena::StaticClass()))
    {
        if (KickFromAircraft && AircraftComponent->CurrentAircraft)
            KickFromAircraft(AircraftComponent);

        return;
    }

    if (!PlayerController->IsInAircraft())
        return;

    PlayerController->StateName = FName(L"Inactive");

    if (PlayerController->Pawn)
        PlayerController->UnPossess();

    UWorld::GetWorld()->AuthorityGameMode->RestartPlayer(PlayerController);
    PlayerController->SetControlRotation(ClientRotation);
    AircraftComponent->OnExitAircraftEvent.Process(PlayerController);

    if (bLateGame)
        PlaceLateGamePawn(PlayerController, (AFortPawn*)PlayerController->Pawn);
}

void UFortControllerComponent_Aircraft__PostLoad()
{
    Hook(ImageBase + Native::World::EnterAircraft, (void (*)(UFortControllerComponent_Aircraft*, AActor*))EnterAircraft, EnterAircraftOG);
    ExecHook(FindFunction(UFortControllerComponent_Aircraft::StaticClass(), "ServerAttemptAircraftJump"), ServerAttemptAircraftJump, ServerAttemptAircraftJumpOG);
}
