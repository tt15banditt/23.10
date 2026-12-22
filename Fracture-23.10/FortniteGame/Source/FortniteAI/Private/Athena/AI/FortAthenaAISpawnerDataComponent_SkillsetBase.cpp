#include "pch.h"
#include "Shared.h"

INIT_MODULE(UFortAthenaAISpawnerDataComponent_SkillsetBase);

static uint64 ProviderDelta = 0;

static UClass* GetDigestedSkillSetClass(UClass* SkillSetClass)
{
    auto SkillSet = SkillSetClass ? SkillSetClass->ClassDefaultObject : nullptr;
    UClass* DigestedSkillSetClass = nullptr;

    if constexpr (VFT::FortniteAI::BotSkillSet_GetDigestedClass != 0)
        if (SkillSet)
            ((UClass** (*)(UObject*, UClass**))SkillSet->VTable[VFT::FortniteAI::BotSkillSet_GetDigestedClass])(SkillSet, &DigestedSkillSetClass);

    return DigestedSkillSetClass;
}

static void GetRuntimeParametersClasses(void* RuntimeParametersProvider, TArray<UClass*>* OutClasses)
{
    auto Component = (UFortAthenaAISpawnerDataComponent_SkillsetBase*)(uint64(RuntimeParametersProvider) - ProviderDelta);

    if (!OutClasses || !Component->IsA(UFortAthenaAISpawnerDataComponent_SkillsetBase::StaticClass()))
        return;

    auto SkillSets = Component->GetSkillSets();

    for (int32 i = 0; i < SkillSets.Num(); i++)
        if (auto DigestedSkillSetClass = GetDigestedSkillSetClass(SkillSets.Data[i]))
            OutClasses->Add(DigestedSkillSetClass);

    SkillSets.Free();
}

static int32 FillRuntimeParameters(void* RuntimeParametersProvider, UObject* RuntimeParameters, int32 SkillLevel, int32 Result)
{
    auto Component = (UFortAthenaAISpawnerDataComponent_SkillsetBase*)(uint64(RuntimeParametersProvider) - ProviderDelta);

    if (!RuntimeParameters || !Component->IsA(UFortAthenaAISpawnerDataComponent_SkillsetBase::StaticClass()))
        return Result;

    auto SkillSets = Component->GetSkillSets();

    for (int32 i = 0; i < SkillSets.Num(); i++)
    {
        auto DigestedSkillSetClass = GetDigestedSkillSetClass(SkillSets.Data[i]);

        if (!DigestedSkillSetClass || !RuntimeParameters->IsA(DigestedSkillSetClass))
            continue;

        if constexpr (VFT::FortniteAI::RuntimeParameters_ApplySkillSet != 0)
            ((void (*)(UObject*, int32, UObject*))RuntimeParameters->VTable[VFT::FortniteAI::RuntimeParameters_ApplySkillSet])(RuntimeParameters, SkillLevel, ((UClass*)SkillSets.Data[i])->ClassDefaultObject);

        break;
    }

    SkillSets.Free();

    return Result;
}

void UFortAthenaAISpawnerDataComponent_SkillsetBase__Init()
{
    if constexpr (VFT::FortniteAI::RuntimeParametersProvider_GetClasses == 0 || VFT::FortniteAI::RuntimeParametersProvider_Fill == 0 || VFT::FortniteAI::BotSkillSet_GetDigestedClass == 0 ||
                  VFT::FortniteAI::RuntimeParameters_ApplySkillSet == 0)
    {
        printf("[FortniteAI] skillset runtime parameter patches skipped, 23.10 vtable indices not set\n");
        return;
    }

    auto ProviderClass = IFortAthenaAIRuntimeParametersProvider::StaticClass();
    auto BaseComponent = UFortAthenaAISpawnerDataComponent::GetDefaultObj();
    auto BaseProvider = BaseComponent ? BaseComponent->GetInterface(ProviderClass) : nullptr;

    if (!BaseProvider)
        return;

    ProviderDelta = uint64(BaseProvider) - uint64(BaseComponent);

    auto BaseInterfaceVft = *(void***)BaseProvider;

    for (int32 i = 0; i < UObject::GObjects->Num(); i++)
    {
        auto Object = UObject::GObjects->GetByIndex(i);

        if (!Object || !Object->IsDefaultObject() || !Object->IsA(UFortAthenaAISpawnerDataComponent_SkillsetBase::StaticClass()))
            continue;

        auto InterfaceVft = *(void***)(uint64(Object) + ProviderDelta);

        if (InterfaceVft == BaseInterfaceVft)
            continue;

        if (InterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_GetClasses] == BaseInterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_GetClasses])
            Patch<void*>(uint64(&InterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_GetClasses]), (void*)GetRuntimeParametersClasses);

        if (InterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_Fill] == BaseInterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_Fill])
            Patch<void*>(uint64(&InterfaceVft[VFT::FortniteAI::RuntimeParametersProvider_Fill]), (void*)FillRuntimeParameters);
    }
}
