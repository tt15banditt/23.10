#include "pch.h"
#include "Shared.h"

INIT_MODULE(ABuildingGameplayActorSentry);

/*
* 23.10: the sentry is the older version (PawnBeingTracked / PawnsInRange, no IdleBehavior, EMP or replicated
* fixed rotation goal). The 32.11 ExecHooks on SetActorToTrack, SetIdleBehavior, SelectClosestIdleRotation,
* SetFixedRotationGoalForReplication, SetStartingIdleRotation and SetEmpApplied have no 23.10 UFunction, and the
* 23.10 native SetSentryState / SetPawnBeingTracked are left in place. Only the vtable / call site hooks remain.
*/

static void (*TickOG)(ABuildingGameplayActorSentry*, float);
static void (*BeginPlayOG)(ABuildingGameplayActorSentry*);
static void (*HandleDamagedOG)(ABuildingGameplayActorSentry*, float, const void*, const void*, const void*, AActor*, AActor*);

static std::unordered_map<ABuildingGameplayActorSentry*, float> AggroTimeRemaining;

template <class T>
static void SetReplicatedProperty(ABuildingGameplayActorSentry* Sentry, T& Property, const std::type_identity_t<T>& Value, const FName& PropertyName)
{
    Sentry->FlushNetDormancy();
    Property = Value;
    UNetPushModelHelpers::MarkPropertyDirty(Sentry, PropertyName);
}

static void SetSentryState(ABuildingGameplayActorSentry* Sentry, EBuildingGameplayActorSentry_State InSentryState)
{
    static auto CurrentSentryStateName = FName(L"CurrentSentryState");

    if constexpr (Member::World::Sentry_ReturnToIdleTimerHandle != 0)
    {
        auto& ReturnToIdleTimerHandle = *(FTimerHandle*)(__int64(Sentry) + Member::World::Sentry_ReturnToIdleTimerHandle);

        if (ReturnToIdleTimerHandle.Handle)
            UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(Sentry, ReturnToIdleTimerHandle);

        ReturnToIdleTimerHandle.Handle = 0;
    }

    SetReplicatedProperty(Sentry, Sentry->CurrentSentryState, InSentryState, CurrentSentryStateName);

    Sentry->BPOnSentryStateChanged();
}

static void SetFixedRotationGoal(ABuildingGameplayActorSentry* Sentry, const FRotator& InFixedRotationGoal)
{
    if constexpr (Member::World::Sentry_FixedRotationGoal != 0)
        *(FRotator*)(__int64(Sentry) + Member::World::Sentry_FixedRotationGoal) = InFixedRotationGoal;
}

static void SetStartingIdleRotation(ABuildingGameplayActorSentry* Sentry, const FRotator& InStartingIdleRotation)
{
    static auto StartingIdleRotationName = FName(L"StartingIdleRotation");

    SetReplicatedProperty(Sentry, Sentry->StartingIdleRotation, InStartingIdleRotation, StartingIdleRotationName);
}

static void SelectClosestIdleRotation(ABuildingGameplayActorSentry* Sentry)
{
    if (!Sentry->bDoesNotRotate)
        SetFixedRotationGoal(Sentry, Sentry->TargetRotationRight);
}

static void IdleRestart(ABuildingGameplayActorSentry* Sentry)
{
    Sentry->bIdleRotationStopped = false;

    SetFixedRotationGoal(Sentry, Sentry->bIdleRotatingRight ? Sentry->TargetRotationRight : Sentry->TargetRotationLeft);
}

static void ReturnToIdle(ABuildingGameplayActorSentry* Sentry)
{
    auto State = Sentry->CurrentSentryState;

    if (State != EBuildingGameplayActorSentry_State::ReturningToIdle && State != EBuildingGameplayActorSentry_State::LocatingDamager)
        return;

    SelectClosestIdleRotation(Sentry);

    if (Sentry->PawnsInRange.Num() > 0)
        SetSentryState(Sentry, EBuildingGameplayActorSentry_State::ActiveIdle);
    else if (Sentry->bGoDormantAfterPassiveIdle)
        SetSentryState(Sentry, EBuildingGameplayActorSentry_State::Dormant);
    else
        SetSentryState(Sentry, EBuildingGameplayActorSentry_State::PassiveIdle);

    Sentry->K2_ExecuteGameplayCue(Sentry->ReturnToIdleGameplayCueTag, FGameplayEffectContextHandle());
}

static void Tick(ABuildingGameplayActorSentry* Sentry, float DeltaSeconds)
{
    TickOG(Sentry, DeltaSeconds);

    if (Sentry->Role != ENetRole::ROLE_Authority)
        return;

    auto AggroTimer = AggroTimeRemaining.find(Sentry);
    auto State = Sentry->CurrentSentryState;

    if (AggroTimer == AggroTimeRemaining.end())
    {
        if (State == EBuildingGameplayActorSentry_State::Tracking && Sentry->PawnBeingTracked)
            AggroTimeRemaining[Sentry] = Sentry->TrackedToAggroDelay.Evaluate();

        return;
    }

    if (State != EBuildingGameplayActorSentry_State::Tracking || !Sentry->PawnBeingTracked)
    {
        AggroTimeRemaining.erase(AggroTimer);
        return;
    }

    AggroTimer->second -= DeltaSeconds;

    if (AggroTimer->second > 0.f)
        return;

    AggroTimeRemaining.erase(AggroTimer);

    SetSentryState(Sentry, EBuildingGameplayActorSentry_State::Aggro);
    Sentry->K2_ExecuteGameplayCue(Sentry->AggroedGameplayCueTag, FGameplayEffectContextHandle());
}

static void BeginPlay(ABuildingGameplayActorSentry* Sentry)
{
    BeginPlayOG(Sentry);

    AggroTimeRemaining.erase(Sentry);

    if (Sentry->Role != ENetRole::ROLE_Authority)
        return;

    if (auto IdleRotationRenderGate = GlobalPtr<uint8>(Native::World::SentryIdleRotationRenderGate); IdleRotationRenderGate && *IdleRotationRenderGate)
        *IdleRotationRenderGate = 0;

    SetStartingIdleRotation(Sentry, Sentry->TargetRotation);
    IdleRestart(Sentry);
}

static void HandleDamaged(ABuildingGameplayActorSentry* Sentry, float Damage, const void* DamageTags, const void* EffectSpec, const void* EffectContext, AActor* EventInstigator, AActor* DamageCauser)
{
    HandleDamagedOG(Sentry, Damage, DamageTags, EffectSpec, EffectContext, EventInstigator, DamageCauser);

    if (!Sentry->bLocateDamagerIfHitWhileIdle || !DamageCauser || Sentry->Role != ENetRole::ROLE_Authority)
        return;

    auto State = Sentry->CurrentSentryState;

    if (State > EBuildingGameplayActorSentry_State::ActiveIdle && State != EBuildingGameplayActorSentry_State::ReturningToIdle)
        return;

    SetSentryState(Sentry, EBuildingGameplayActorSentry_State::LocatingDamager);

    auto Camera = Sentry->CameraStaticMeshComp;
    auto CameraLocation = Camera ? Camera->K2_GetComponentToWorld().Translation : FVector();
    auto Direction = DamageCauser->K2_GetActorLocation() - CameraLocation;
    auto Normal = Direction;
    auto SquareSum = Direction.X * Direction.X + Direction.Y * Direction.Y + Direction.Z * Direction.Z;

    if (SquareSum != 1.0)
    {
        if (SquareSum < double(1.e-4f))
            Normal = FVector();
        else
            Normal = Direction * (1.0 / sqrt(SquareSum));
    }

    FRotator LookRotation{};

    LookRotation.Yaw = atan2(Normal.Y, Normal.X) * 180.0 / 3.14159265358979323846;
    LookRotation.Pitch = atan2(Normal.Z, sqrt(Normal.X * Normal.X + Normal.Y * Normal.Y)) * 180.0 / 3.14159265358979323846;
    LookRotation.Roll = 0.0;

    double PitchClampMin = Sentry->SentryPitchClampMin;
    double PitchClampMax = Sentry->SentryPitchClampMax;
    double Pitch = LookRotation.Pitch;

    LookRotation.Pitch = Pitch >= PitchClampMin ? (PitchClampMax < Pitch ? PitchClampMax : Pitch) : PitchClampMin;

    SetFixedRotationGoal(Sentry, LookRotation);
}

void ABuildingGameplayActorSentry__Init()
{
    Hook<ABuildingGameplayActorSentry>(VFT::World::Sentry_Tick, Tick, TickOG);
    Hook<ABuildingGameplayActorSentry>(VFT::World::Sentry_BeginPlay, BeginPlay, BeginPlayOG);
    Hook<ABuildingGameplayActorSentry>(VFT::World::Sentry_HandleDamaged, HandleDamaged, HandleDamagedOG);

    Rel32Hook(ImageBase + Native::World::SentryReturnToIdleCallA + 3, ReturnToIdle);
    Rel32Hook(ImageBase + Native::World::SentryReturnToIdleCallB + 3, ReturnToIdle);
    Rel32Hook(ImageBase + Native::World::SentryIdleRestartCall + 3, IdleRestart);
}
