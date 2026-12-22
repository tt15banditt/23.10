#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationRegistry.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationTaskNode.h"
#include "FortniteGame/Source/FortniteGame/Public/Conversation/FortConversationTaskNode.h"

INIT_MODULE(UFortConversationChoiceWithPreviewNode);

static FString TagContainerToString(const FGameplayTagContainer& Tags)
{
    std::wstring Result = L"(GameplayTags=(";

    for (int32 i = 0; i < Tags.GameplayTags.Num(); i++)
    {
        if (i > 0)
            Result += L",";

        auto TagName = Tags.GameplayTags.Data[i].TagName.ToString();
        Result += L"(TagName=\"" + std::wstring(TagName.begin(), TagName.end()) + L"\")";
    }

    Result += L"))";

    return FString(Result.c_str());
}

static void FillChoice(UFortConversationChoiceWithPreviewNode* Node, const FConversationContext* Context, FClientConversationOptionEntry* ChoiceEntry)
{
    auto Parent = Node->ParentNode;

    if (!Parent || !Parent->IsA(UConversationTaskNode::StaticClass()) || !Context || !Context->ActiveConversation || !Context->ConversationRegistry)
        return;

    if constexpr (VFT::Plugins::ConversationTaskNode_GatherChoices == 0 || VFT::Plugins::FortConversationTaskNode_CanPreviewChoice == 0 || VFT::Plugins::FortConversationTaskNode_GatherPreviewExtraData == 0)
        return;
    else
    {
        for (auto& Connection : ((UConversationNodeWithLinks*)Parent)->OutputConnections)
        {
            // 23.10: no ActiveConversationGraph, children are resolved registry-wide.
            auto Child = (UFortConversationTaskNode*)GetRuntimeNodeFromGUID(Context->ConversationRegistry, Connection, nullptr);

            if (!Child || !Child->IsA(UFortConversationTaskNode::StaticClass()))
                continue;

            if (!Node->OptionalChildChoiceTagFilter.TagName.IsNone() && !Child->NodeTags.HasTag(Node->OptionalChildChoiceTagFilter))
                continue;

            auto ChildContext = Conv::CreateChildContext(Context, Child);

            if (CheckRequirements(Child, ChildContext) == EConversationRequirementResult::FailedAndHidden)
            {
                Conv::Free(ChildContext);
                continue;
            }

            TArray<FConversationBranchPoint> ChildChoices;
            ((void (*)(UConversationTaskNode*, TArray<FConversationBranchPoint>*, const FConversationContext*))Child->VTable[VFT::Plugins::ConversationTaskNode_GatherChoices])(Child, &ChildChoices, ChildContext);

            auto bPreviewed = false;

            if (ChildChoices.Num() > 0)
            {
                auto& ChildOption = ChildChoices.Data[0].ClientChoice;

                if (((bool (*)(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*))Child->VTable[VFT::Plugins::FortConversationTaskNode_CanPreviewChoice])(Child, ChildContext, &ChildOption))
                {
                    auto PreviewTags = TagContainerToString(Child->NodeTags);

                    AddExtraData(ChoiceEntry->ExtraData, L"preview_tags", PreviewTags);
                    ((void (*)(UFortConversationTaskNode*, const FConversationContext*, const FClientConversationOptionEntry*, TArray<FConversationNodeParameterPair>*))Child->VTable[VFT::Plugins::FortConversationTaskNode_GatherPreviewExtraData])(Child, ChildContext, &ChildOption, &ChoiceEntry->ExtraData);

                    PreviewTags.Free();
                    bPreviewed = true;
                }
            }

            Conv::DestroyArray(ChildChoices);
            Conv::Free(ChildContext);

            if (bPreviewed)
                break;
        }
    }
}

/*
* 23.10: FillChoice is a BlueprintNativeEvent UFunction on UConversationChoiceNode, so the override goes through its exec.
* The parameters are read first, then the untouched frame runs the original FillChoice_Implementation.
*/
static void (*FillChoiceOG)(UObject*, FFrame&, void*);
static void execFillChoice(UObject* Context, FFrame& Stack, void* Ret)
{
    if (!Context || !Context->IsA(UFortConversationChoiceWithPreviewNode::StaticClass()))
        return FillChoiceOG(Context, Stack, Ret);

    Conv::FFrameCursor Cursor(Stack);
    Conv::TStepTemp<FConversationContext> ConversationContext;
    auto& InContext = ConversationContext.StepRef(Stack);
    Conv::TStepTemp<FClientConversationOptionEntry> ChoiceEntryTemp;
    auto& ChoiceEntry = ChoiceEntryTemp.StepRef(Stack);

    Cursor.Restore(Stack);
    FillChoiceOG(Context, Stack, Ret);

    if (&ChoiceEntry != ChoiceEntryTemp.Temp)
        FillChoice((UFortConversationChoiceWithPreviewNode*)Context, &InContext, &ChoiceEntry);
}

void UFortConversationChoiceWithPreviewNode__Init()
{
    ExecHook(UConversationChoiceNode::StaticClass()->GetFunction(FName(L"FillChoice")), execFillChoice, FillChoiceOG);
}