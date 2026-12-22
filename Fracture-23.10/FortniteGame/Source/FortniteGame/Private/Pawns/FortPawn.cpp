#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/Quests/FortQuestManager.h"

INIT_POSTLOAD(AFortPawn);

static void (*EmoteStoppedOG)(UObject*, FFrame&, void*);

static void MovingEmoteStopped(UObject* Context, FFrame& Stack)
{
    Stack.IncrementCode();

    auto Pawn = (AFortPlayerPawnAthena*)Context;
    auto OldEmote = Pawn->LastReplicatedEmoteExecuted;

    Pawn->bMovingEmote = false;
    Pawn->bMovingEmoteForwardOnly = false;
    Pawn->bMovingEmoteFollowingOnly = false;
    Pawn->LastReplicatedEmoteExecuted = nullptr;
    Pawn->OnRep_LastReplicatedEmoteExecuted(OldEmote);
}

static void EmoteStopped(UObject* Context, FFrame& Stack)
{
    UFortItemDefinition* MontageItemDef;

    Stack.StepCompiledIn(&MontageItemDef);
    Stack.IncrementCode();

    auto Pawn = (AFortPlayerPawnAthena*)Context;

    if (Pawn->LastReplicatedEmoteExecuted == MontageItemDef)
    {
        Pawn->LastReplicatedEmoteExecuted = nullptr;
        Pawn->OnRep_LastReplicatedEmoteExecuted(MontageItemDef);
    }

    callOG(Pawn, Stack.CurrentNativeFunction, EmoteStopped, MontageItemDef);
}

using FOnDamageServer = void (*)(AFortPawn*, float, const FGameplayTagContainer&, const FVector&, const FHitResult&, AController*, AActor*, const FGameplayEffectContextHandle&);

static FOnDamageServer OnDamageServerOG;
static FOnDamageServer OnDamageServerAltOG;

// Diagnostics for "the pickaxe does 40 to bots instead of 20": every hit a player lands, with the damage the server applied, shows whether
// the server applies the hit twice, once at double damage, or once at 20 (then the client only shows it twice).
static void LogPlayerHit(const char* Thunk, AFortPawn* Pawn, float Damage, AController* InstigatedBy, AActor* DamageCauser, bool bCriticalHit)
{
    static int32 Logged = 0;

    if (Logged >= 40 || !InstigatedBy || !InstigatedBy->IsA(AFortPlayerControllerAthena::StaticClass()))
        return;

    Logged++;

    auto Weapon = DamageCauser && DamageCauser->IsA(AFortWeapon::StaticClass()) ? (AFortWeapon*)DamageCauser : nullptr;

    BotDiag("[FortniteAI] hit (%s): %s hit %s for %.1f with %s%s, health now %.1f", Thunk, InstigatedBy->GetName().c_str(), Pawn->GetName().c_str(), Damage,
            Weapon && Weapon->WeaponData ? Weapon->WeaponData->GetName().c_str() : DamageCauser ? DamageCauser->GetName().c_str() : "nothing", bCriticalHit ? " (critical)" : "",
            Pawn->GetHealth());
}

static void HandleOnDamageServer(FOnDamageServer OG, const char* Thunk, AFortPawn* Pawn, float Damage, const FGameplayTagContainer& DamageTags, const FVector& Momentum, const FHitResult& HitInfo,
                                 AController* InstigatedBy, AActor* DamageCauser, const FGameplayEffectContextHandle& EffectContext)
{
    auto Context = *(FFortGameplayEffectContext**)(__int64(&EffectContext) + Member::Pawn::EffectContextHandle_Data);
    bool bCriticalHit = Context && Context->bIsCriticalHit;

    FPendingDamageTaken Pending{};

    if (PendingDamageTaken.Victim.Get() == Pawn)
        std::swap(Pending, PendingDamageTaken);

    OG(Pawn, Damage, DamageTags, Momentum, HitInfo, InstigatedBy, DamageCauser, EffectContext);

    LogPlayerHit(Thunk, Pawn, Damage, InstigatedBy, DamageCauser, bCriticalHit);

    auto PlayerController = ResolvePlayerController(InstigatedBy);

    if (Pending.Victim.Get() == Pawn && PlayerController && ResolvePlayerController(Pending.DamageSource.Get()) == PlayerController)
        SendDamageVerbs(PlayerController, Pawn, Pending, Damage, bCriticalHit);

    FreeGameplayTags(Pending.DamageSourceTags);
    FreeGameplayTags(Pending.DamageTypeTags);
}

static void OnDamageServer(AFortPawn* Pawn, float Damage, const FGameplayTagContainer& DamageTags, const FVector& Momentum, const FHitResult& HitInfo, AController* InstigatedBy, AActor* DamageCauser,
                           const FGameplayEffectContextHandle& EffectContext)
{
    HandleOnDamageServer(OnDamageServerOG, "main", Pawn, Damage, DamageTags, Momentum, HitInfo, InstigatedBy, DamageCauser, EffectContext);
}

static void OnDamageServerAlt(AFortPawn* Pawn, float Damage, const FGameplayTagContainer& DamageTags, const FVector& Momentum, const FHitResult& HitInfo, AController* InstigatedBy, AActor* DamageCauser,
                              const FGameplayEffectContextHandle& EffectContext)
{
    HandleOnDamageServer(OnDamageServerAltOG, "alt", Pawn, Damage, DamageTags, Momentum, HitInfo, InstigatedBy, DamageCauser, EffectContext);
}

void AFortPawn__PostLoad()
{
    auto PawnClass = AFortPlayerPawnAthena::StaticClass();

    ExecHook(PawnClass->GetFunction(FName(L"MovingEmoteStopped")), MovingEmoteStopped);
    ExecHook(PawnClass->GetFunction(FName(L"EmoteStopped")), EmoteStopped, EmoteStoppedOG);

    Hook(ImageBase + Native::Pawn::OnDamageServer, OnDamageServer, OnDamageServerOG);
    Hook(ImageBase + Native::Pawn::OnDamageServerAlt, OnDamageServerAlt, OnDamageServerAltOG);
}
