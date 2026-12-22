#pragma once
#include "pch.h"
#include "Core.hpp"
#include "Offsets.h"
#include <source_location>
#include <cstdarg>
#include <share.h>

// 23.10 SDK: Dumper-7 moved these into sub-namespaces because of name collisions (see SDK/NameCollisions.inl).
using FTransform = SDK::CoreUObject::FTransform;
using FColor = SDK::CoreUObject::FColor;
using ULevel = SDK::Engine::ULevel;
using UPlayer = SDK::Engine::UPlayer;
using UMaterial = SDK::Engine::UMaterial;
using UFont = SDK::Engine::UFont;
using UModel = SDK::Engine::UModel;
using UCanvas = SDK::Engine::UCanvas;

/*
* Fracture: offset guards. An Offsets.h entry of 0 makes the address equal to ImageBase (or the vtable
* index 0); every helper below treats that as "not found for 23.10", logs the call site once and skips it.
*/
inline bool IsUnresolved(uint64_t _Ptr)
{
    return _Ptr < ImageBase + 0x1000;
}

inline void LogUnresolved(const char* _What, const std::source_location& _Loc)
{
    const char* _File = _Loc.file_name();

    for (auto _Ch = _File; *_Ch; _Ch++)
        if (*_Ch == '\\' || *_Ch == '/')
            _File = _Ch + 1;

    printf("[Fracture] %s skipped at %s:%u (23.10 offset not set in Offsets/)\n", _What, _File, _Loc.line());
}

/*
* Bot / navigation diagnostics: printed to the server console and appended to
* %LOCALAPPDATA%\FortniteGame\Saved\FractureBotDiag.log, so a match can be checked afterwards without the console.
* Game thread only.
*/
inline void BotDiag(const char* _Format, ...)
{
    static FILE* _File = nullptr;
    static bool _bOpened = false;
    char _Line[1024];
    va_list _Args;

    va_start(_Args, _Format);
    vsnprintf(_Line, sizeof(_Line), _Format, _Args);
    va_end(_Args);

    printf("%s\n", _Line);

    if (!_bOpened)
    {
        _bOpened = true;
        wchar_t _LocalAppData[MAX_PATH];

        if (GetEnvironmentVariableW(L"LOCALAPPDATA", _LocalAppData, MAX_PATH))
            _File = _wfsopen((std::wstring(_LocalAppData) + L"\\FortniteGame\\Saved\\FractureBotDiag.log").c_str(), L"a", _SH_DENYNO);
    }

    if (!_File)
        return;

    SYSTEMTIME _Now;
    GetLocalTime(&_Now);
    fprintf(_File, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] %s\n", _Now.wYear, _Now.wMonth, _Now.wDay, _Now.wHour, _Now.wMinute, _Now.wSecond, _Now.wMilliseconds, _Line);
    fflush(_File);
}

/* Native function pointer from an Offsets.h RVA, nullptr when the RVA is 0. Always null-check before calling. */
template <typename _Ft>
inline _Ft NativeFn(uint64_t _Rva)
{
    return _Rva ? (_Ft)(ImageBase + _Rva) : nullptr;
}

/* Global variable access from an Offsets.h RVA; writes are skipped and reads return the default when it is 0. */
template <typename _Tp>
inline void WriteGlobal(uint64_t _Rva, _Tp _Val, const std::source_location _Loc = std::source_location::current())
{
    if (!_Rva)
        return LogUnresolved("WriteGlobal", _Loc);

    *(_Tp*)(ImageBase + _Rva) = _Val;
}

template <typename _Tp>
inline _Tp ReadGlobal(uint64_t _Rva, _Tp _Default = _Tp())
{
    return _Rva ? *(_Tp*)(ImageBase + _Rva) : _Default;
}

template <typename _Tp>
inline _Tp* GlobalPtr(uint64_t _Rva)
{
    return _Rva ? (_Tp*)(ImageBase + _Rva) : nullptr;
}

template <typename T = UObject>
inline T* GetFirstInstance(const UClass* Class = T::StaticClass())
{
    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Obj = UObject::GObjects->GetByIndex(i);

        if (Obj && !Obj->IsDefaultObject() && Obj->IsA(Class))
            return (T*)Obj;
    }

    return nullptr;
}

template <typename T>
inline T* FindCachedObject(std::optional<T*>& Cache, const wchar_t* Path)
{
    if (!Cache)
        Cache = FindObject<T>(Path);

    return *Cache;
}

template <typename T = AActor>
inline void GetAll(const UClass* Class, TArray<T*>& Out)
{
    UGameplayStatics::GetAllActorsOfClass(UWorld::GetWorld(), (UClass*)Class, (TArray<AActor*>*)&Out);
}

template <typename T = AActor>
inline void GetAll(TArray<T*>& Out)
{
    GetAll<T>(T::StaticClass(), Out);
}

inline AActor* SpawnActor(const UClass* Class, const FTransform& Transform, AActor* Owner = nullptr, ESpawnActorCollisionHandlingMethod CollisionOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn)
{
    auto Actor = UGameplayStatics::BeginDeferredActorSpawnFromClass(UWorld::GetWorld(), (UClass*)Class, Transform, CollisionOverride, Owner);

    return UGameplayStatics::FinishSpawningActor(Actor, Transform);
}

inline AActor* SpawnActor(const UClass* Class, FVector Loc, FRotator Rot = {}, AActor* Owner = nullptr)
{
    return SpawnActor(Class, UKismetMathLibrary::MakeTransform(Loc, Rot, FVector(1, 1, 1)), Owner);
}

template <typename T>
inline T* SpawnActor(const UClass* Class, FVector Loc, FRotator Rot = {}, AActor* Owner = nullptr)
{
    return (T*)SpawnActor(Class, Loc, Rot, Owner);
}

template <typename T>
inline T* SpawnActor(const UClass* Class, const FTransform& Transform, AActor* Owner = nullptr)
{
    return (T*)SpawnActor(Class, Transform, Owner);
}

template <typename T>
inline T* SpawnActor(FVector Loc, FRotator Rot = {}, AActor* Owner = nullptr)
{
    return (T*)SpawnActor(T::StaticClass(), Loc, Rot, Owner);
}

template <typename T = AActor>
inline T* SpawnActorUnfinished(const UClass* Class, FVector Loc, FRotator Rot = {}, AActor* Owner = nullptr)
{
    return (T*)UGameplayStatics::BeginDeferredActorSpawnFromClass(UWorld::GetWorld(), (UClass*)Class, UKismetMathLibrary::MakeTransform(Loc, Rot, FVector(1, 1, 1)), ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn, Owner);
}

template <typename T = AActor>
inline T* FinishSpawnActor(AActor* Actor, FVector Loc, FRotator Rot)
{
    return (T*)UGameplayStatics::FinishSpawningActor(Actor, UKismetMathLibrary::MakeTransform(Loc, Rot, FVector(1, 1, 1)));
}

inline void* _NpFH = nullptr;

template <class _Ot = void*>
void Hook(uint64_t _Ptr, void* _Detour, _Ot& _Orig = _NpFH, const std::source_location _Loc = std::source_location::current())
{
    if (IsUnresolved(_Ptr))
        return LogUnresolved("Hook", _Loc);

    MH_CreateHook((LPVOID)_Ptr, _Detour, (LPVOID*)(std::is_same_v<_Ot, void*> ? nullptr : &_Orig));
}

inline void VirtualSwap(void** VTable, uint32_t Index, void* Detour)
{
    if (!VTable || !Index)
    {
        printf("[Fracture] VirtualSwap skipped (vtable index not set for 23.10)\n");
        return;
    }

    DWORD Protect;
    VirtualProtect(&VTable[Index], 8, PAGE_EXECUTE_READWRITE, &Protect);
    VTable[Index] = Detour;
    VirtualProtect(&VTable[Index], 8, Protect, &Protect);
}

template <class _Ct, class _Ot = void*>
void Hook(uint32_t _Ind, void* _Detour, _Ot& _Orig = _NpFH, const std::source_location _Loc = std::source_location::current())
{
    if (!_Ind)
        return LogUnresolved("VFT hook", _Loc);

    auto _Vt = static_cast<UObject*>(_Ct::GetDefaultObj())->VTable; // IInterface also has VTable

    if constexpr (!std::is_same_v<_Ot, void*>)
        _Orig = (_Ot)_Vt[_Ind];

    VirtualSwap(_Vt, _Ind, _Detour);
}

template <class _Ct>
void HookEvery(uint32_t _Ind, void* _Detour, const std::source_location _Loc = std::source_location::current())
{
    if (!_Ind)
        return LogUnresolved("HookEvery", _Loc);

    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Obj = UObject::GObjects->GetByIndex(i);

        if (Obj && Obj->IsDefaultObject() && Obj->IsA(_Ct::StaticClass()))
            VirtualSwap(Obj->VTable, _Ind, _Detour);
    }
}

// 32.11 had UClass::FindFunction(const char*); the 23.10 SDK only has GetFunction(FName).
inline UFunction* FindFunction(const UClass* Class, const char* Name)
{
    if (!Class || !Name)
        return nullptr;
    wchar_t WName[256];
    size_t Len = 0;
    mbstowcs_s(&Len, WName, Name, _TRUNCATE);
    return Class->GetFunction(FName(WName));
}

template <class _Ot = void*>
void ExecHook(UFunction* _Fn, void* _Detour, _Ot& _Orig = _NpFH)
{
    if (!_Fn)
        return;

    if constexpr (!std::is_same_v<_Ot, void*>)
        _Orig = (_Ot)_Fn->ExecFunction;

    _Fn->ExecFunction = (UFunction::FNativeFuncPtr)_Detour;
}

template <class _Pt>
void Patch(uint64_t _Ptr, _Pt _Val, const std::source_location _Loc = std::source_location::current())
{
    if (IsUnresolved(_Ptr))
        return LogUnresolved("Patch", _Loc);

    DWORD Protect;
    VirtualProtect((LPVOID)_Ptr, sizeof(_Pt), PAGE_EXECUTE_READWRITE, &Protect);
    *(_Pt*)_Ptr = _Val;
    VirtualProtect((LPVOID)_Ptr, sizeof(_Pt), Protect, &Protect);
}

inline void* AllocateNear(uint64_t _Ptr)
{
    SYSTEM_INFO _Info;
    GetSystemInfo(&_Info);

    const uint64_t _Granularity = _Info.dwAllocationGranularity;
    const uint64_t _Lowest = uint64_t(_Info.lpMinimumApplicationAddress);
    const uint64_t _Highest = uint64_t(_Info.lpMaximumApplicationAddress);
    const uint64_t _Min = _Ptr > _Lowest + 0x7FFF0000 ? _Ptr - 0x7FFF0000 : _Lowest;
    const uint64_t _Max = _Ptr + 0x7FFF0000 < _Highest ? _Ptr + 0x7FFF0000 : _Highest;

    for (auto _Address = (_Ptr & ~(_Granularity - 1)) - _Granularity; _Address >= _Min && _Address < _Ptr; _Address -= _Granularity)
    {
        if (auto _Page = VirtualAlloc((LPVOID)_Address, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))
            return _Page;
    }

    for (auto _Address = (_Ptr & ~(_Granularity - 1)) + _Granularity; _Address + 0x1000 <= _Max; _Address += _Granularity)
    {
        if (auto _Page = VirtualAlloc((LPVOID)_Address, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))
            return _Page;
    }

    return nullptr;
}

inline void Rel32Hook(uint64_t _Ptr, void* _Detour, const std::source_location _Loc = std::source_location::current())
{
    if (IsUnresolved(_Ptr - 1))
        return LogUnresolved("Rel32Hook", _Loc);

    uint8_t _Jmp[] = { 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    *(void**)(_Jmp + 6) = _Detour;

    auto _Page = AllocateNear(_Ptr);

    if (!_Page)
        return;

    memcpy(_Page, _Jmp, sizeof(_Jmp));
    Patch<int32_t>(_Ptr, int32_t(uint64_t(_Page) - (_Ptr + 4)));
}

inline std::vector<void (*)()> Initters;
inline std::vector<void (*)()> PostLoaders;
inline std::vector<void (*)()> Tickers;

#define INIT_MODULE(Name)                                                                          \
    void Name##__Init();                                                                           \
    auto Initter__##Name = ([]() { Initters.push_back(Name##__Init); return 1; })();

#define INIT_POSTLOAD(Name)                                                                        \
    void Name##__PostLoad();                                                                       \
    auto PostLoader__##Name = ([]() { PostLoaders.push_back(Name##__PostLoad); return 1; })();

#define INIT_TICKER(Name)                                                                          \
    void Name##__Tick();                                                                           \
    auto Ticker__##Name = ([]() { Tickers.push_back(Name##__Tick); return 1; })();

#define callOG(_Tr, _Fn, _Th, ...)                                 \
    ([&]()                                                         \
    {                                                              \
        _Fn->ExecFunction = (UFunction::FNativeFuncPtr)_Th##OG;    \
        _Tr->_Th(__VA_ARGS__);                                     \
        _Fn->ExecFunction = (UFunction::FNativeFuncPtr)_Th;        \
    })()

#define callOGWithRet(_Tr, _Fn, _Th, ...)                          \
    ([&]()                                                         \
    {                                                              \
        _Fn->ExecFunction = (UFunction::FNativeFuncPtr)_Th##OG;    \
        auto _Rt = _Tr->_Th(__VA_ARGS__);                          \
        _Fn->ExecFunction = (UFunction::FNativeFuncPtr)_Th;        \
        return _Rt;                                                \
    })()

inline TMap<FName, FRealCurve*>& GetRowMap(const UCurveTable* CurveTable)
{
    return *(TMap<FName, FRealCurve*>*)(__int64(CurveTable) + 0x30);
}

inline void GetOwnedGameplayTags(const UObject* Object, FGameplayTagContainer& OwnedTags)
{
    if (auto Interface = Object ? Object->GetInterface(IGameplayTagAssetInterface::StaticClass()) : nullptr)
        ((void (*)(void*, FGameplayTagContainer*))(*(void***)Interface)[0x2])(Interface, &OwnedTags);
}

inline void FreeGameplayTags(FGameplayTagContainer& Tags)
{
    Tags.GameplayTags.Free();
    Tags.ParentTags.Free();
}

struct FNativeDelegate
{
    uint8* Instance;
    int32 Size;
};

struct FSharedRef
{
    void* Object;
    void* SharedReferenceCount;
};

struct FJsonKey
{
    const wchar_t* Data;
    int32 Len;
};

enum class EHttpRequestStatus : int32
{
    NotStarted,
    Processing,
    Failed,
    Failed_ConnectionError,
    Succeeded
};
