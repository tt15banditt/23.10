#include "pch.h"
#include "Shared.h"

INIT_MODULE(ABuildingFoundation);

static void (*SetDynamicFoundationEnabledOG)(UObject*, FFrame&, void*);
static void SetDynamicFoundationEnabled(UObject* Context, FFrame& Stack, void* Ret)
{
    static auto SelectAndSetupMyBuildingLevel = NativeFn<bool (*)(ABuildingFoundation*, void*)>(Native::World::SelectAndSetupMyBuildingLevel);
    static auto StreamInMyBuilding = NativeFn<void (*)(ABuildingFoundation*, bool)>(Native::World::StreamInMyBuilding);

    // 23.10: without the streaming natives the game's own implementation runs
    if (!SelectAndSetupMyBuildingLevel || !StreamInMyBuilding)
        return SetDynamicFoundationEnabledOG(Context, Stack, Ret);

    bool bEnabled;
    Stack.StepCompiledIn(&bEnabled);
    Stack.IncrementCode();

    auto Foundation = (ABuildingFoundation*)Context;

    Foundation->DynamicFoundationRepData.EnabledState = bEnabled ? EDynamicFoundationEnabledState::Enabled : EDynamicFoundationEnabledState::Disabled;
    Foundation->OnRep_DynamicFoundationRepData();

    Foundation->FoundationEnabledState = bEnabled ? EDynamicFoundationEnabledState::Enabled : EDynamicFoundationEnabledState::Disabled;

    bool bSetup = true;

    if (bEnabled && Foundation->LevelToStream.ComparisonIndex == 0)
        bSetup = SelectAndSetupMyBuildingLevel(Foundation, nullptr);

    if (bSetup)
        StreamInMyBuilding(Foundation, false);
}

static void SetDynamicFoundationTransform(UObject* Context, FFrame& Stack, void* Ret)
{
    FTransform NewTransformTemp{};
    auto& NewTransform = Stack.StepCompiledInRef(&NewTransformTemp);
    Stack.IncrementCode();

    auto Foundation = (ABuildingFoundation*)Context;

    Foundation->DynamicFoundationTransform = NewTransform;
    Foundation->DynamicFoundationRepData.Rotation = UKismetMathLibrary::Quat_Rotator(NewTransform.Rotation);
    Foundation->DynamicFoundationRepData.Translation = NewTransform.Translation;
    Foundation->StreamingData.FoundationLocation = NewTransform.Translation;
    Foundation->OnRep_DynamicFoundationRepData();
}

void ABuildingFoundation__Init()
{
    ExecHook(FindFunction(ABuildingFoundation::StaticClass(), "SetDynamicFoundationEnabled"), SetDynamicFoundationEnabled, SetDynamicFoundationEnabledOG);
    ExecHook(FindFunction(ABuildingFoundation::StaticClass(), "SetDynamicFoundationTransform"), SetDynamicFoundationTransform);
}
