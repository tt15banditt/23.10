#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationInstance.h"

INIT_MODULE(UConversationContextHelpers);

static void SetResult(FFrame& Stack, FConversationTaskResult* Ret, EConversationTaskResultType Type)
{
    Conv::TStepTemp<FConversationContext> ConversationContext;
    ConversationContext.StepRef(Stack);
    Stack.IncrementCode();

    Conv::SetResult(*Ret, Type);
}

static void AdvanceConversation(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    SetResult(Stack, Ret, EConversationTaskResultType::AdvanceConversation);
}

static void ReturnToLastClientChoice(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    SetResult(Stack, Ret, EConversationTaskResultType::ReturnToLastClientChoice);
}

static void ReturnToCurrentClientChoice(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    SetResult(Stack, Ret, EConversationTaskResultType::ReturnToCurrentClientChoice);
}

static void ReturnToConversationStart(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    SetResult(Stack, Ret, EConversationTaskResultType::ReturnToConversationStart);
}

static void AbortConversation(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    SetResult(Stack, Ret, EConversationTaskResultType::AbortConversation);
}

static void AdvanceConversationWithChoice(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    Conv::TStepTemp<FConversationContext> ConversationContext;
    ConversationContext.StepRef(Stack);

    Conv::TStepTemp<FAdvanceConversationRequest> ChoiceTemp;
    auto& Choice = ChoiceTemp.StepRef(Stack);
    Stack.IncrementCode();

    Conv::SetResult(*Ret, EConversationTaskResultType::AdvanceConversationWithChoice, &Choice);
}

static void PauseConversationAndSendClientChoices(UObject* Context, FFrame& Stack, FConversationTaskResult* Ret)
{
    Conv::TStepTemp<FConversationContext> ConversationContext;
    ConversationContext.StepRef(Stack);

    Conv::TStepTemp<FClientConversationMessage> MessageTemp;
    auto& Message = MessageTemp.StepRef(Stack);
    Stack.IncrementCode();

    Conv::SetResult(*Ret, EConversationTaskResultType::PauseConversationAndSendClientChoices, nullptr, &Message);
}

static void MakeConversationParticipant(UObject* Context, FFrame& Stack)
{
    Conv::TStepTemp<FConversationContext> ConversationContextTemp;
    auto& ConversationContext = ConversationContextTemp.StepRef(Stack);
    AActor* ParticipantActor = nullptr;
    FGameplayTag ParticipantTag{};

    Stack.StepCompiledIn(&ParticipantActor);
    Stack.StepCompiledIn(&ParticipantTag);
    Stack.IncrementCode();

    if (ParticipantActor && ParticipantTag.TagName.ComparisonIndex != 0 && ConversationContext.ActiveConversation)
        ServerAssignParticipant(ConversationContext.ActiveConversation, ParticipantTag, ParticipantActor);
}

void UConversationContextHelpers__Init()
{
    auto Class = UConversationContextHelpers::StaticClass();

    ExecHook(Class->GetFunction(FName(L"AdvanceConversation")), AdvanceConversation);
    ExecHook(Class->GetFunction(FName(L"AdvanceConversationWithChoice")), AdvanceConversationWithChoice);
    ExecHook(Class->GetFunction(FName(L"PauseConversationAndSendClientChoices")), PauseConversationAndSendClientChoices);
    ExecHook(Class->GetFunction(FName(L"ReturnToLastClientChoice")), ReturnToLastClientChoice);
    ExecHook(Class->GetFunction(FName(L"ReturnToCurrentClientChoice")), ReturnToCurrentClientChoice);
    ExecHook(Class->GetFunction(FName(L"ReturnToConversationStart")), ReturnToConversationStart);
    ExecHook(Class->GetFunction(FName(L"AbortConversation")), AbortConversation);
    ExecHook(Class->GetFunction(FName(L"MakeConversationParticipant")), MakeConversationParticipant);
}
