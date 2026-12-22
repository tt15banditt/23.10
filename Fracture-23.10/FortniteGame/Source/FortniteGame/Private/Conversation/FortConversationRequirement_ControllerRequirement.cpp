#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortConversationRequirement_ControllerRequirement.h"
#include "FortniteGame/Source/FortniteGame/Private/Conversation/FortConversationRequirement_HasService.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortConversationTaskNode_SellItem.h"

INIT_MODULE(UFortConversationRequirement_ControllerRequirement);

static void ResolveParticipant(AActor* Participant, AActor*& OutActor, AController*& OutController)
{
    OutActor = Participant;
    OutController = nullptr;

    if (!Participant)
        return;

    if (Participant->IsA(AController::StaticClass()))
    {
        OutController = (AController*)Participant;
        OutActor = OutController->Pawn;
    }
    else if (Participant->IsA(APawn::StaticClass()))
        OutController = ((APawn*)Participant)->Controller;
}

bool IsControllerRequirementMet(UFortControllerRequirement* Requirement, const FConversationContext* Context, const FGameplayTag& ParticipantID)
{
    auto Conversation = Context ? Context->ActiveConversation : nullptr;

    if (!Requirement || !Conversation)
        return false;

    AActor* Subject = nullptr;
    AActor* Other = nullptr;

    for (auto& Entry : Conversation->Participants.List)
    {
        if (Entry.ParticipantID.TagName == ParticipantID.TagName)
            Subject = Entry.Actor;
        else if (!Other)
            Other = Entry.Actor;
    }

    FControllerRequirementTestContext RequestContext{};

    ResolveParticipant(Subject, RequestContext.TestSubjectActor, RequestContext.TestSubjectController);
    ResolveParticipant(Other, RequestContext.OtherActor, RequestContext.OtherController);

    return Requirement->IsRequirementMet(RequestContext);
}

EConversationRequirementResult IsRequirementSatisfied(UFortConversationRequirement_ControllerRequirement* Node, const FConversationContext* Context)
{
    return IsControllerRequirementMet(Node->Requirement, Context, Node->ParticipantID) ? EConversationRequirementResult::Passed : EConversationRequirementResult::FailedAndHidden;
}

/* 23.10: IsRequirementSatisfied is a BlueprintNativeEvent UFunction, so the class override goes through its exec instead of a vtable slot. */
static void (*IsRequirementSatisfiedOG)(UObject*, FFrame&, EConversationRequirementResult*);
static void execIsRequirementSatisfied(UObject* Context, FFrame& Stack, EConversationRequirementResult* Ret)
{
    if (!Context || !Context->IsA(UFortConversationRequirement_ControllerRequirement::StaticClass()))
        return IsRequirementSatisfiedOG(Context, Stack, Ret);

    Conv::TStepTemp<FConversationContext> ConversationContext;
    auto& InContext = ConversationContext.StepRef(Stack);
    Stack.IncrementCode();

    *Ret = IsRequirementSatisfied((UFortConversationRequirement_ControllerRequirement*)Context, &InContext);
}

void UFortConversationRequirement_ControllerRequirement__Init()
{
    ExecHook(UConversationRequirementNode::StaticClass()->GetFunction(FName(L"IsRequirementSatisfied")), execIsRequirementSatisfied, IsRequirementSatisfiedOG);
}
