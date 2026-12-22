#include "pch.h"
#include "Shared.h"

INIT_MODULE(AFortAthenaLivingWorldStaticPointProvider);

// Offset of the IFortAthenaLivingWorldPointProviderInterface sub-object, read from the class interface table (32.11: 0x2A8).
static uint64 PointProviderInterfaceOffset = 0;

static void EnablePointProvider(void* PointProviderInterface)
{
    static auto EnablePointProvider = NativeFn<void (*)(UFortAthenaLivingWorldManager*, const UObject*)>(Native::Plugins::LivingWorldManager_EnablePointProvider);

    auto PointProvider = (AFortAthenaLivingWorldStaticPointProvider*)(uint64(PointProviderInterface) - PointProviderInterfaceOffset);

    if (EnablePointProvider && PointProvider->CachedLivingWorldManager)
        EnablePointProvider(PointProvider->CachedLivingWorldManager, PointProvider);
}

static void DisablePointProvider(void* PointProviderInterface)
{
    static auto DisablePointProvider = NativeFn<void (*)(UFortAthenaLivingWorldManager*, const UObject*)>(Native::Plugins::LivingWorldManager_DisablePointProvider);

    auto PointProvider = (AFortAthenaLivingWorldStaticPointProvider*)(uint64(PointProviderInterface) - PointProviderInterfaceOffset);

    if (DisablePointProvider && PointProvider->CachedLivingWorldManager)
        DisablePointProvider(PointProvider->CachedLivingWorldManager, PointProvider);
}

static void (*RegisterToLivingWorldManagerOG)(void*, UObject*);
static void RegisterToLivingWorldManager(void* PointProviderInterface, UObject* PointProvider)
{
    auto LivingWorldManager = PointProvider ? UFortAthenaLivingWorldManager::GetLivingWorldManager(PointProvider) : nullptr;

    // 23.10 has no RegisteredPointProvidersCount; the native registration (PointProviders array) always runs.
    RegisterToLivingWorldManagerOG(PointProviderInterface, PointProvider);

    if (!LivingWorldManager)
        return;

    // 23.10 has no light / water body / dynamic POI point providers.
    if (PointProvider->IsA(AFortAthenaLivingWorldStaticPointProvider::StaticClass()))
        ((AFortAthenaLivingWorldStaticPointProvider*)PointProvider)->CachedLivingWorldManager = LivingWorldManager;
    else if (PointProvider->IsA(AFortAthenaPatrolPathPointProvider::StaticClass()))
        ((AFortAthenaPatrolPathPointProvider*)PointProvider)->CachedLivingWorldManager = LivingWorldManager;
    else if (PointProvider->IsA(AFortAthenaLivingWorldVolume::StaticClass()))
        ((AFortAthenaLivingWorldVolume*)PointProvider)->CachedLivingWorldManager = LivingWorldManager;
}

void AFortAthenaLivingWorldStaticPointProvider__Init()
{
    auto DefaultObject = static_cast<UObject*>(AFortAthenaLivingWorldStaticPointProvider::GetDefaultObj());
    auto BaseInterface = DefaultObject->GetInterface(IFortAthenaLivingWorldPointProviderInterface::StaticClass());

    if (BaseInterface)
        PointProviderInterfaceOffset = uint64(BaseInterface) - uint64(DefaultObject);

    if constexpr (VFT::Plugins::LivingWorldPointProvider_EnablePointProvider != 0 && VFT::Plugins::LivingWorldPointProvider_DisablePointProvider != 0)
    {
        auto BaseInterfaceVft = BaseInterface ? *(void***)BaseInterface : nullptr;

        for (int32 i = 0; i < UObject::GObjects->Num() && BaseInterfaceVft; i++)
        {
            auto Object = UObject::GObjects->GetByIndex(i);

            if (!Object || !Object->IsDefaultObject() || !Object->IsA(AFortAthenaLivingWorldStaticPointProvider::StaticClass()))
                continue;

            auto InterfaceVft = *(void***)(uint64(Object) + PointProviderInterfaceOffset);

            if (InterfaceVft[VFT::Plugins::LivingWorldPointProvider_EnablePointProvider] == BaseInterfaceVft[VFT::Plugins::LivingWorldPointProvider_EnablePointProvider])
                Patch<void*>(uint64(&InterfaceVft[VFT::Plugins::LivingWorldPointProvider_EnablePointProvider]), (void*)EnablePointProvider);

            if (InterfaceVft[VFT::Plugins::LivingWorldPointProvider_DisablePointProvider] == BaseInterfaceVft[VFT::Plugins::LivingWorldPointProvider_DisablePointProvider])
                Patch<void*>(uint64(&InterfaceVft[VFT::Plugins::LivingWorldPointProvider_DisablePointProvider]), (void*)DisablePointProvider);
        }
    }
    else
        printf("[Fracture] LivingWorld point provider Enable/Disable patch skipped (VFT::Plugins::LivingWorldPointProvider_* not set for 23.10)\n");

    Hook(ImageBase + Native::Plugins::LivingWorldPointProvider_RegisterToLivingWorldManager, RegisterToLivingWorldManager, RegisterToLivingWorldManagerOG);
}
