#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationInstance.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationRegistry.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationTaskNode.h"

INIT_MODULE(UConversationLinkNode);

static void GatherChoices(UConversationLinkNode* Node, TArray<FConversationBranchPoint>* BranchBuilder, const FConversationContext* Context)
{
    auto Conversation = Context->ActiveConversation;
    auto Registry = Context->ConversationRegistry;

    if (!Conversation || !Registry)
        return;

    TArray<FGuid> PotentialStartingPoints;
    GetOutputLinkGUIDs(Registry, PotentialStartingPoints, nullptr, Node->RemoteEntryTag);

    if (PotentialStartingPoints.Num() > 0)
    {
        TArray<FGuid> LegalStartingPoints;
        DetermineBranches(Conversation, LegalStartingPoints, PotentialStartingPoints, EConversationRequirementResult::FailedButVisible);

        auto ReturnScopeContext = Conv::CreateReturnScopeContext(Context, Node->Compiled_NodeGUID);
        GenerateChoicesForDestinations(*BranchBuilder, ReturnScopeContext, LegalStartingPoints);
        Conv::Free(ReturnScopeContext);
        LegalStartingPoints.Free();
    }

    PotentialStartingPoints.Free();
}

void UConversationLinkNode__Init()
{
    VirtualSwap(UConversationLinkNode::GetDefaultObj()->VTable, VFT::Plugins::ConversationTaskNode_GatherChoices, GatherChoices);
}
