#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationTaskNode.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationInstance.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationParticipantComponent.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationRegistry.h"

static EConversationRequirementResult MergeRequirements(EConversationRequirementResult Current, EConversationRequirementResult Other)
{
    return uint8(Other) > uint8(Current) ? Other : Current;
}

EConversationRequirementResult CheckRequirements(UConversationTaskNode* Node, const FConversationContext* Context)
{
    static auto CheckRequirements = NativeFn<EConversationRequirementResult (*)(UConversationTaskNode*, const FConversationContext*)>(Native::Plugins::ConversationTaskNode_CheckRequirements);

    if (CheckRequirements)
        return CheckRequirements(Node, Context);

    // 23.10 fallback: same merge as UConversationTaskNode::CheckRequirements through the IsRequirementSatisfied UFunctions.
    auto World = Context && Context->ActiveConversation ? GetWorld(Context->ActiveConversation) : nullptr;
    auto PreviousWorldContextObj = Node->EvalWorldContextObj;

    Node->EvalWorldContextObj = World;
    auto Result = Node->IsRequirementSatisfied(*Context);
    Node->EvalWorldContextObj = PreviousWorldContextObj;

    for (int32 i = 0; i < Node->SubNodes.Num() && Result != EConversationRequirementResult::FailedAndHidden; i++)
    {
        auto RequirementNode = (UConversationRequirementNode*)Node->SubNodes.Data[i];

        if (!RequirementNode || !RequirementNode->IsA(UConversationRequirementNode::StaticClass()))
            continue;

        auto PreviousRequirementWorldContextObj = RequirementNode->EvalWorldContextObj;

        RequirementNode->EvalWorldContextObj = World;
        Result = MergeRequirements(Result, RequirementNode->IsRequirementSatisfied(*Context));
        RequirementNode->EvalWorldContextObj = PreviousRequirementWorldContextObj;
    }

    return Result;
}

void GenerateNextChoices(UConversationTaskNode* Node, TArray<FConversationBranchPoint>& BranchBuilder, const FConversationContext* Context)
{
    if constexpr (VFT::Plugins::ConversationTaskNode_GenerateNextChoices != 0)
        ((void (*)(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*))Node->VTable[VFT::Plugins::ConversationTaskNode_GenerateNextChoices])(Node, &BranchBuilder, Context);
    else
        GenerateChoicesForDestinations(BranchBuilder, Context, Node->OutputConnections); // base UConversationTaskNode behaviour
}

void GenerateChoicesForDestinations(TArray<FConversationBranchPoint>& BranchBuilder, const FConversationContext* Context, const TArray<FGuid>& CandidateDestinations)
{
    static auto GenerateChoicesForDestinations = NativeFn<void (*)(TArray<FConversationBranchPoint>*, const FConversationContext*, const TArray<FGuid>*)>(Native::Plugins::ConversationTaskNode_GenerateChoicesForDestinations);

    if (GenerateChoicesForDestinations)
        return GenerateChoicesForDestinations(&BranchBuilder, Context, &CandidateDestinations);

    if constexpr (VFT::Plugins::ConversationTaskNode_GatherChoices != 0)
    {
        auto Registry = Context->ConversationRegistry;

        for (int32 i = 0; i < CandidateDestinations.Num() && Registry; i++)
        {
            auto DestinationNode = (UConversationTaskNode*)GetRuntimeNodeFromGUID(Registry, CandidateDestinations.Data[i], nullptr);

            if (!DestinationNode || !DestinationNode->IsA(UConversationTaskNode::StaticClass()))
                continue;

            auto DestinationContext = Conv::CreateChildContext(Context, DestinationNode);
            auto RequirementResult = CheckRequirements(DestinationNode, DestinationContext);

            if (RequirementResult != EConversationRequirementResult::FailedAndHidden)
            {
                auto StartingIndex = BranchBuilder.Num();

                ((void (*)(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*))DestinationNode->VTable[VFT::Plugins::ConversationTaskNode_GatherChoices])(DestinationNode, &BranchBuilder, DestinationContext);

                if (RequirementResult == EConversationRequirementResult::FailedButVisible)
                    for (int32 x = StartingIndex; x < BranchBuilder.Num(); x++)
                        BranchBuilder.Data[x].ClientChoice.ChoiceType = EConversationChoiceType::UserChoiceUnavailable;
            }

            Conv::Free(DestinationContext);
        }
    }
}

void ExecuteTaskNodeWithSideEffects(UConversationTaskNode* Node, const FConversationContext* Context, FConversationTaskResult* OutResult)
{
    auto Conversation = Context->ActiveConversation;
    auto PreviousEvalWorldContextObj = Node->EvalWorldContextObj;

    Node->EvalWorldContextObj = Conversation ? GetWorld(Conversation) : nullptr;
    memset(OutResult, 0, sizeof(FConversationTaskResult));

    if (Context->bServer)
    {
        *OutResult = Node->ExecuteTaskNode(*Context);

        if (Conv::CanConversationContinue(*OutResult))
        {
            for (int32 i = 0; i < Node->SubNodes.Num(); i++)
            {
                auto SideEffectNode = (UConversationSideEffectNode*)Node->SubNodes.Data[i];

                if (!SideEffectNode || !SideEffectNode->IsA(UConversationSideEffectNode::StaticClass()))
                    continue;

                auto PreviousSideEffectWorldContextObj = SideEffectNode->EvalWorldContextObj;

                SideEffectNode->EvalWorldContextObj = Conversation ? GetWorld(Conversation) : nullptr;
                SideEffectNode->ServerCauseSideEffect(*Context);
                SideEffectNode->EvalWorldContextObj = PreviousSideEffectWorldContextObj;
            }

            if (Conversation)
                for (auto Actor : GetParticipantActors(Conversation))
                    if (auto Component = FindFor(Actor))
                        ServerNotifyExecuteTaskAndSideEffects(Component, GetCurrentNodeHandle(Conversation), nullptr);
        }
    }

    Node->EvalWorldContextObj = PreviousEvalWorldContextObj;
}
