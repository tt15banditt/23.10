#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "FortniteGame/Source/FortniteGame/Private/Conversation/FortConversationRequirement_HasService.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortConversationRequirement_ControllerRequirement.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortConversationTaskNode_SellItem.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortNonPlayerConversationParticipantComponent.h"

INIT_MODULE(UFortConversationRequirement_HasService);

EConversationRequirementResult IsRequirementSatisfied(UFortConversationRequirement_HasService* Node, const FConversationContext* Context)
{
    auto NPCComponent = GetNPCComponent(Context);

    if (!NPCComponent || !FindSupportedService(NPCComponent, Node->ServiceTag, Node->bRequireExactMatch))
        return EConversationRequirementResult::FailedAndHidden;

    return EConversationRequirementResult::Passed;
}

/* 23.10: IsRequirementSatisfied is a BlueprintNativeEvent UFunction, so the class override goes through its exec instead of a vtable slot. */
static void (*IsRequirementSatisfiedOG)(UObject*, FFrame&, EConversationRequirementResult*);
static void execIsRequirementSatisfied(UObject* Context, FFrame& Stack, EConversationRequirementResult* Ret)
{
    if (!Context || !Context->IsA(UFortConversationRequirement_HasService::StaticClass()))
        return IsRequirementSatisfiedOG(Context, Stack, Ret);

    Conv::TStepTemp<FConversationContext> ConversationContext;
    auto& InContext = ConversationContext.StepRef(Stack);
    Stack.IncrementCode();

    *Ret = IsRequirementSatisfied((UFortConversationRequirement_HasService*)Context, &InContext);
}

void UFortConversationRequirement_HasService__Init()
{
    ExecHook(UConversationRequirementNode::StaticClass()->GetFunction(FName(L"IsRequirementSatisfied")), execIsRequirementSatisfied, IsRequirementSatisfiedOG);
}
