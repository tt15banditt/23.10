#include "pch.h"
#include "Shared.h"
#include "Engine/Source/Runtime/Engine/Public/TimerManager.h"

INIT_TICKER(FTimerManager);

inline constexpr bool bNativeTimers = Native::Engine::GetWorldTimerManager && Native::Engine::FindTimer && Native::Engine::InternalClearTimer && Native::Engine::BindTimerDelegate && Native::Engine::MakeUnifiedTimerDelegate && Native::Engine::InternalSetTimer && Native::Engine::DestroyDelegate;

/*
* Fallback when the 23.10 timer natives are not set: one-shot timers kept here and fired from the Tickers.
* Fallback handles have the top bit set so ClearTimer can tell them apart from engine handles.
*/
struct FFallbackTimer
{
    TWeakObjectPtr<AActor> Actor;
    void (*Callback)(AActor*);
    uint64 Handle;
    double FireTime;
};

static std::vector<FFallbackTimer> FallbackTimers;
static uint64 NextFallbackHandle = 1;

void ClearTimer(AActor* Actor, uint64& Handle)
{
    if (Handle & (1ull << 63))
    {
        std::erase_if(FallbackTimers, [&](const FFallbackTimer& Timer) { return Timer.Handle == Handle; });
        Handle = 0;
        return;
    }

    if constexpr (bNativeTimers)
    {
        static auto GetWorldTimerManager = NativeFn<void* (*)(AActor*)>(Native::Engine::GetWorldTimerManager);
        static auto FindTimer = NativeFn<void* (*)(void*, uint64*)>(Native::Engine::FindTimer);
        static auto InternalClearTimer = NativeFn<void (*)(void*, uint64)>(Native::Engine::InternalClearTimer);

        auto TimerManager = GetWorldTimerManager(Actor);

        if (FindTimer(TimerManager, &Handle))
            InternalClearTimer(TimerManager, Handle);
    }
    else if (Handle && Actor)
    {
        FTimerHandle TimerHandle{ Handle };
        UKismetSystemLibrary::K2_ClearAndInvalidateTimerHandle(Actor, TimerHandle);
    }

    Handle = 0;
}

void SetActorTimer(AActor* Actor, void* Callback, uint64& Handle, float Delay)
{
    if constexpr (bNativeTimers)
    {
        static auto BindTimerDelegate = NativeFn<void (*)(FNativeDelegate*, UObject*, void*)>(Native::Engine::BindTimerDelegate);
        static auto GetWorldTimerManager = NativeFn<void* (*)(AActor*)>(Native::Engine::GetWorldTimerManager);
        static auto MakeUnifiedTimerDelegate = NativeFn<void* (*)(uint8*, FNativeDelegate*)>(Native::Engine::MakeUnifiedTimerDelegate);
        static auto InternalSetTimer = NativeFn<void (*)(void*, uint64*, uint8*, float, const void*)>(Native::Engine::InternalSetTimer);
        static auto DestroyDelegate = NativeFn<void (*)(FNativeDelegate*)>(Native::Engine::DestroyDelegate);

        FNativeDelegate TimerDelegate{};
        alignas(16) uint8 UnifiedTimerDelegate[0x80]{}; // 32.11: 0x48, oversized for the 5.1 layout
        struct { uint8 bLoop; uint8 bMaxOncePerFrame; float FirstDelay; } TimerParameters{ 0, 0, -1.f };

        BindTimerDelegate(&TimerDelegate, Actor, Callback);
        MakeUnifiedTimerDelegate(UnifiedTimerDelegate, &TimerDelegate);
        InternalSetTimer(GetWorldTimerManager(Actor), &Handle, UnifiedTimerDelegate, Delay, &TimerParameters);
        DestroyDelegate((FNativeDelegate*)UnifiedTimerDelegate);
        DestroyDelegate(&TimerDelegate);
    }
    else
    {
        ClearTimer(Actor, Handle);

        if (!Actor || !Callback || Delay <= 0.f)
            return;

        Handle = (1ull << 63) | NextFallbackHandle++;
        FallbackTimers.push_back({ TWeakObjectPtr<AActor>(Actor), (void (*)(AActor*))Callback, Handle, UGameplayStatics::GetTimeSeconds(Actor) + Delay });
    }
}

void FTimerManager__Tick()
{
    if (FallbackTimers.empty())
        return;

    auto Now = UGameplayStatics::GetTimeSeconds(UWorld::GetWorld());
    std::vector<FFallbackTimer> Due;

    std::erase_if(FallbackTimers, [&](const FFallbackTimer& Timer)
    {
        if (!Timer.Actor.Get())
            return true;

        if (Timer.FireTime > Now)
            return false;

        Due.push_back(Timer);
        return true;
    });

    for (auto& Timer : Due)
    {
        if (auto Actor = Timer.Actor.Get())
            Timer.Callback(Actor);
    }
}
