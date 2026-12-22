#include "pch.h"
#include "Shared.h"

INIT_MODULE(AFortPhysicsPawn);

static void ServerMove(UObject* Context, FFrame& Stack, void* Ret)
{
    FReplicatedPhysicsPawnState InState{};
    Stack.StepCompiledIn(&InState);
    Stack.IncrementCode();

    auto Pawn = (AFortPhysicsPawn*)Context;

    // 23.10 replicates the rotation as a plain quat (32.11 scrambled it and needed the X/Y/Z/W fixup)
    auto RootComponent = Pawn->RootComponent && Pawn->RootComponent->IsA(UPrimitiveComponent::StaticClass()) ? (UPrimitiveComponent*)Pawn->RootComponent : nullptr;

    if (RootComponent)
    {
        FTransform Transform{};
        Transform.Rotation = InState.Rotation;
        Transform.Translation = InState.Translation;
        Transform.Scale3D = FVector(1, 1, 1);

        RootComponent->K2_SetWorldTransform(Transform, false, nullptr, true);
        RootComponent->SetPhysicsLinearVelocity(InState.LinearVelocity, false, FName());
        RootComponent->SetPhysicsAngularVelocityInRadians(InState.AngularVelocity, false, FName());
    }
}

void AFortPhysicsPawn__Init()
{
    ExecHook(AFortPhysicsPawn::StaticClass()->GetFunction(FName(L"ServerMove")), ServerMove);
    ExecHook(AFortPhysicsPawn::StaticClass()->GetFunction(FName(L"ServerMoveReliable")), ServerMove);
}
