#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationInstance.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationParticipantComponent.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationRegistry.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationTaskNode.h"

struct FCheckpoint
{
    FConversationBranchPoint ClientBranchPoint;
    TArray<FConversationChoiceReference> ScopeStack;
};

/* 23.10: used while the Member::Plugins::ConversationInstance_* offsets are 0 (the state has no UPROPERTY in the SDK). */
struct FInstanceState
{
    TArray<FClientConversationOptionEntry> CurrentUserChoices;
    FGameplayTag StartingEntryGameplayTag;
    FConversationBranchPoint StartingBranchPoint;
    FConversationBranchPoint CurrentBranchPoint;
    TArray<FCheckpoint> ClientBranchPoints;
    TArray<FConversationBranchPoint> CurrentBranchPoints;
    TArray<FConversationChoiceReference> ScopeStack;
    FRandomStream ConversationRNG;
    bool bConversationStarted;
};

static std::unordered_map<UConversationInstance*, FInstanceState> InstanceStates;

template <typename T>
static T& InstanceMember(UConversationInstance* Conversation, uint32 Offset, T FInstanceState::*Fallback)
{
    return Offset ? *(T*)(uint64(Conversation) + Offset) : InstanceStates[Conversation].*Fallback;
}

TArray<FClientConversationOptionEntry>& GetCurrentUserChoices(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_CurrentUserChoices, &FInstanceState::CurrentUserChoices);
}

static FGameplayTag& GetStartingEntryGameplayTag(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_StartingEntryGameplayTag, &FInstanceState::StartingEntryGameplayTag);
}

static FConversationBranchPoint& GetStartingBranchPoint(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_StartingBranchPoint, &FInstanceState::StartingBranchPoint);
}

static FConversationBranchPoint& GetCurrentBranchPoint(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_CurrentBranchPoint, &FInstanceState::CurrentBranchPoint);
}

FConversationNodeHandle& GetCurrentNodeHandle(UConversationInstance* Conversation)
{
    return GetCurrentBranchPoint(Conversation).ClientChoice.ChoiceReference.NodeReference;
}

static TArray<FCheckpoint>& GetClientBranchPoints(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_ClientBranchPoints, &FInstanceState::ClientBranchPoints);
}

static TArray<FConversationBranchPoint>& GetCurrentBranchPoints(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_CurrentBranchPoints, &FInstanceState::CurrentBranchPoints);
}

static TArray<FConversationChoiceReference>& GetScopeStack(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_ScopeStack, &FInstanceState::ScopeStack);
}

static FRandomStream& GetConversationRNG(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_ConversationRNG, &FInstanceState::ConversationRNG);
}

static bool& GetbConversationStarted(UConversationInstance* Conversation)
{
    return InstanceMember(Conversation, Member::Plugins::ConversationInstance_bConversationStarted, &FInstanceState::bConversationStarted);
}

template <typename T>
static void ResetArray(TArray<T>& Array)
{
    for (int32 i = 0; i < Array.Num(); i++)
        Conv::Destroy(Array.Data[i]);

    Array.NumElements = 0;
}

template <typename T>
static void AddCopy(TArray<T>& Array, const T& Element)
{
    Array.Reserve(1);
    memset(&Array.Data[Array.Num()], 0, sizeof(T));
    Conv::Copy(Array.Data[Array.Num()], Element);
    Array.NumElements++;
}

static void ModifyCurrentConversationNode(UConversationInstance* Conversation, const FConversationBranchPoint& NewBranchPoint);
static void ProcessCurrentConversationNode(UConversationInstance* Conversation);

UObject* GetWorld(UObject* Object)
{
    for (auto Outer = Object; Outer; Outer = Outer->Outer)
        if (Outer->IsA(UWorld::StaticClass()))
            return Outer;

    return nullptr;
}

std::vector<AActor*> GetParticipantActors(UConversationInstance* Conversation)
{
    std::vector<AActor*> Actors;

    for (int32 i = 0; i < Conversation->Participants.List.Num(); i++)
        Actors.push_back(Conversation->Participants.List.Data[i].Actor);

    return Actors;
}

static FConversationContext* CreateServerContext(UConversationInstance* Conversation)
{
    return Conv::CreateServerContext(Conversation, nullptr, GetFromWorld(GetWorld(Conversation)));
}

static UConversationNode* ResolveNode(UConversationInstance* Conversation, const FConversationNodeHandle& Handle)
{
    auto Registry = GetFromWorld(GetWorld(Conversation));

    // 23.10: UConversationInstance has no ActiveConversationGraph, nodes are resolved registry-wide.
    return Registry ? GetRuntimeNodeFromGUID(Registry, Handle.NodeGUID, nullptr) : nullptr;
}

static void ServerRemoveParticipant(UConversationInstance* Conversation, const FGameplayTag& ParticipantID, const FConversationParticipants& PreservedParticipants)
{
    auto& List = Conversation->Participants.List;

    for (int32 i = 0; i < List.Num(); i++)
    {
        auto& Entry = List.Data[i];

        if (Entry.ParticipantID.TagName != ParticipantID.TagName)
            continue;

        auto OldParticipant = FindFor(Entry.Actor);

        if (OldParticipant && GetbConversationStarted(Conversation))
            ServerNotifyConversationEnded(OldParticipant, Conversation, PreservedParticipants);

        List.Remove(i);
        break;
    }
}

void ServerAssignParticipant(UConversationInstance* Conversation, const FGameplayTag& ParticipantID, AActor* ParticipantActor)
{
    if (ParticipantID.TagName.ComparisonIndex == 0 || !ParticipantActor)
        return;

    ServerRemoveParticipant(Conversation, ParticipantID, Conversation->Participants);

    FConversationParticipantEntry NewEntry{};
    NewEntry.ParticipantID = ParticipantID;
    NewEntry.Actor = ParticipantActor;
    Conversation->Participants.List.Add(NewEntry);

    if (GetbConversationStarted(Conversation))
        if (auto ParticipantComponent = FindFor(ParticipantActor))
            ServerNotifyConversationStarted(ParticipantComponent, Conversation, ParticipantID);
}

static int32 ChooseBranchIndex(UConversationInstance* Conversation, int32 NumBranchIndices)
{
    if (NumBranchIndices <= 0)
        return 0;

    auto& ConversationRNG = GetConversationRNG(Conversation);
    auto Seed = (uint32(ConversationRNG.Seed) * 196314165U) + 907633515U;
    ConversationRNG.Seed = int32(Seed);

    uint32 FractionBits = 0x3F800000U | (Seed >> 9);
    float Fraction = *(float*)&FractionBits - 1.0f;

    return int32(Fraction * float(NumBranchIndices));
}

static void PopClientBranchPoint(UConversationInstance* Conversation)
{
    auto& ClientBranchPoints = GetClientBranchPoints(Conversation);

    if (ClientBranchPoints.Num() <= 0)
        return;

    auto& Checkpoint = ClientBranchPoints.Data[ClientBranchPoints.Num() - 1];

    Conv::Destroy(Checkpoint.ClientBranchPoint);
    Conv::DestroyArray(Checkpoint.ScopeStack);
    ClientBranchPoints.NumElements--;
}

static void ResetConversationProgress(UConversationInstance* Conversation)
{
    GetStartingEntryGameplayTag(Conversation).TagName.ComparisonIndex = 0;
    Conv::Reset(GetStartingBranchPoint(Conversation));
    Conv::Reset(GetCurrentBranchPoint(Conversation));
    ResetArray(GetCurrentBranchPoints(Conversation));

    while (GetClientBranchPoints(Conversation).Num() > 0)
        PopClientBranchPoint(Conversation);

    ResetArray(GetCurrentUserChoices(Conversation));
}

void DetermineBranches(UConversationInstance* Conversation, TArray<FGuid>& EnabledPaths, const TArray<FGuid>& SourceList, EConversationRequirementResult MaximumRequirementResult)
{
    auto Context = CreateServerContext(Conversation);
    auto Registry = GetFromWorld(GetWorld(Conversation));

    for (int32 i = 0; i < SourceList.Num(); i++)
    {
        auto TestNode = Registry ? GetRuntimeNodeFromGUID(Registry, SourceList.Data[i], nullptr) : nullptr;

        if (TestNode && TestNode->IsA(UConversationTaskNode::StaticClass()) && CheckRequirements((UConversationTaskNode*)TestNode, Context) <= MaximumRequirementResult)
            EnabledPaths.Add(SourceList.Data[i]);
    }

    Conv::Free(Context);
}

void ServerAbortConversation(UConversationInstance* Conversation)
{
    if (GetbConversationStarted(Conversation))
    {
        if constexpr (VFT::Plugins::ConversationInstance_OnConversationEnded != 0)
            ((void (*)(UConversationInstance*))Conversation->VTable[VFT::Plugins::ConversationInstance_OnConversationEnded])(Conversation);

        auto ParticipantsCopy = Conv::Allocate<FConversationParticipants>();
        Conv::Copy(*ParticipantsCopy, Conversation->Participants);

        for (int32 i = 0; i < ParticipantsCopy->List.Num(); i++)
            ServerRemoveParticipant(Conversation, ParticipantsCopy->List.Data[i].ParticipantID, *ParticipantsCopy);

        Conv::Free(ParticipantsCopy);
    }

    ResetConversationProgress(Conversation);
    GetbConversationStarted(Conversation) = false;
}

void ServerStartConversation(UConversationInstance* Conversation, const FGameplayTag& EntryPoint, UConversationDatabase* Graph)
{
    ResetConversationProgress(Conversation);
    GetStartingEntryGameplayTag(Conversation) = EntryPoint;

    auto Registry = GetFromWorld(GetWorld(Conversation));
    TArray<FGuid> PotentialStartingPoints;

    if (Registry)
        GetOutputLinkGUIDs(Registry, PotentialStartingPoints, Graph, EntryPoint);

    if (PotentialStartingPoints.Num() == 0)
    {
        ServerAbortConversation(Conversation);
        return;
    }

    TArray<FGuid> LegalStartingPoints;
    DetermineBranches(Conversation, LegalStartingPoints, PotentialStartingPoints, EConversationRequirementResult::FailedButVisible);
    PotentialStartingPoints.Free();

    if (LegalStartingPoints.Num() == 0)
    {
        ServerAbortConversation(Conversation);
        return;
    }

    auto StartingGuid = LegalStartingPoints.Data[ChooseBranchIndex(Conversation, LegalStartingPoints.Num())];

    Conv::Reset(GetStartingBranchPoint(Conversation));
    GetStartingBranchPoint(Conversation).ClientChoice.ChoiceReference.NodeReference.NodeGUID = StartingGuid;
    Conv::Reset(GetCurrentBranchPoint(Conversation));
    GetCurrentBranchPoint(Conversation).ClientChoice.ChoiceReference.NodeReference.NodeGUID = StartingGuid;
    LegalStartingPoints.Free();

    auto& List = Conversation->Participants.List;

    for (int32 i = 0; i < List.Num(); i++)
        if (auto ParticipantComponent = FindFor(List.Data[i].Actor))
            ServerNotifyConversationStarted(ParticipantComponent, Conversation, List.Data[i].ParticipantID);

    GetbConversationStarted(Conversation) = true;

    LARGE_INTEGER Cycles;
    QueryPerformanceCounter(&Cycles);

    auto& ConversationRNG = GetConversationRNG(Conversation);
    ConversationRNG.InitialSeed = int32(Cycles.LowPart);
    ConversationRNG.Seed = int32(Cycles.LowPart);

    if constexpr (VFT::Plugins::ConversationInstance_OnConversationStarted != 0)
        ((void (*)(UConversationInstance*))Conversation->VTable[VFT::Plugins::ConversationInstance_OnConversationStarted])(Conversation);

    ProcessCurrentConversationNode(Conversation);
}

static FConversationBranchPoint* FindBranchPointFromClientChoice(UConversationInstance* Conversation, const FConversationChoiceReference& InChoice)
{
    auto& CurrentBranchPoints = GetCurrentBranchPoints(Conversation);

    for (int32 i = 0; i < CurrentBranchPoints.Num(); i++)
    {
        auto& BranchPoint = CurrentBranchPoints.Data[i];

        if (BranchPoint.ClientChoice.ChoiceType != EConversationChoiceType::ServerOnly && Conv::IsIdentical(BranchPoint.ClientChoice.ChoiceReference, InChoice))
            return &BranchPoint;
    }

    return nullptr;
}

static void ModifyCurrentConversationNode(UConversationInstance* Conversation, const FConversationChoiceReference& NewChoice)
{
    auto BranchPoint = Conv::Allocate<FConversationBranchPoint>();
    Conv::Copy(BranchPoint->ClientChoice.ChoiceReference, NewChoice);

    ModifyCurrentConversationNode(Conversation, *BranchPoint);
    Conv::Free(BranchPoint);
}

void ServerAdvanceConversation(UConversationInstance* Conversation, const FAdvanceConversationRequest& InChoicePicked)
{
    if (!GetbConversationStarted(Conversation) || !Conv::IsValid(GetCurrentBranchPoint(Conversation).ClientChoice.ChoiceReference))
        return;

    TArray<FConversationBranchPoint> CandidateDestinations;
    auto ServerContext = CreateServerContext(Conversation);
    auto& Choice = InChoicePicked.Choice;

    if (Conv::IsValid(Choice.NodeReference) || Choice.NodeParameters.Num() > 0)
    {
        auto BranchPoint = FindBranchPointFromClientChoice(Conversation, Choice);

        if (!BranchPoint)
        {
            Conv::Free(ServerContext);

            auto Context = CreateServerContext(Conversation);

            for (auto Actor : GetParticipantActors(Conversation))
                if (auto ParticipantComponent = FindFor(Actor))
                    SendClientUpdatedChoices(ParticipantComponent, Context, true);

            Conv::Free(Context);
            return;
        }

        AddCopy(CandidateDestinations, *BranchPoint);

        auto TaskNode = ResolveNode(Conversation, CandidateDestinations.Data[0].ClientChoice.ChoiceReference.NodeReference);

        if (TaskNode && TaskNode->IsA(UConversationTaskNode::StaticClass()))
        {
            auto& SubNodes = ((UConversationTaskNode*)TaskNode)->SubNodes;

            for (int32 i = 0; i < SubNodes.Num(); i++)
            {
                auto SubNode = SubNodes.Data[i];

                if (SubNode && SubNode->IsA(UConversationChoiceNode::StaticClass()))
                {
                    if constexpr (VFT::Plugins::ConversationChoiceNode_NotifyChoicePickedByUser != 0)
                        ((void (*)(UConversationSubNode*, const FConversationContext*, const FClientConversationOptionEntry*))SubNode->VTable[VFT::Plugins::ConversationChoiceNode_NotifyChoicePickedByUser])(SubNode, ServerContext, &CandidateDestinations.Data[0].ClientChoice);

                    break;
                }
            }
        }
    }
    else
    {
        auto& ScopeStack = GetScopeStack(Conversation);
        auto& CurrentBranchPoints = GetCurrentBranchPoints(Conversation);

        if (CurrentBranchPoints.Num() == 0 && ScopeStack.Num() > 0)
        {
            auto ReturnChoice = Conv::Allocate<FConversationChoiceReference>();
            Conv::Copy(*ReturnChoice, ScopeStack.Data[ScopeStack.Num() - 1]);

            Conv::Free(ServerContext);
            ModifyCurrentConversationNode(Conversation, *ReturnChoice);
            Conv::Free(ReturnChoice);
            return;
        }

        for (int32 i = 0; i < CurrentBranchPoints.Num(); i++)
            if (Conv::IsChoiceAvailable(CurrentBranchPoints.Data[i].ClientChoice))
                AddCopy(CandidateDestinations, CurrentBranchPoints.Data[i]);
    }

    TArray<FConversationBranchPoint> ValidDestinations;
    auto RequirementContext = CreateServerContext(Conversation);

    for (int32 i = 0; i < CandidateDestinations.Num(); i++)
    {
        auto& BranchPoint = CandidateDestinations.Data[i];
        auto TaskNode = ResolveNode(Conversation, BranchPoint.ClientChoice.ChoiceReference.NodeReference);

        if (TaskNode && TaskNode->IsA(UConversationTaskNode::StaticClass()))
        {
            auto Node = (UConversationTaskNode*)TaskNode;

            if (!Node->bIgnoreRequirementsWhileAdvancingConversations && CheckRequirements(Node, RequirementContext) != EConversationRequirementResult::Passed)
                continue;
        }

        AddCopy(ValidDestinations, BranchPoint);
    }

    Conv::Free(RequirementContext);
    Conv::Free(ServerContext);
    Conv::DestroyArray(CandidateDestinations);

    if (ValidDestinations.Num() == 0)
        ServerAbortConversation(Conversation);
    else
        ModifyCurrentConversationNode(Conversation, ValidDestinations.Data[ChooseBranchIndex(Conversation, ValidDestinations.Num())]);

    Conv::DestroyArray(ValidDestinations);
}

static void PushClientBranchPoint(UConversationInstance* Conversation)
{
    auto& ClientBranchPoints = GetClientBranchPoints(Conversation);

    ClientBranchPoints.Reserve(1);

    auto& Checkpoint = ClientBranchPoints.Data[ClientBranchPoints.Num()];
    memset(&Checkpoint, 0, sizeof(FCheckpoint));
    ClientBranchPoints.NumElements++;

    Conv::Copy(Checkpoint.ClientBranchPoint, GetCurrentBranchPoint(Conversation));
    Conv::CopyArray(Checkpoint.ScopeStack, GetScopeStack(Conversation));
}

static void RestoreCheckpoint(UConversationInstance* Conversation, int32 Index)
{
    auto& Checkpoint = GetClientBranchPoints(Conversation).Data[Index];
    auto BranchPoint = Conv::Allocate<FConversationBranchPoint>();
    Conv::Copy(*BranchPoint, Checkpoint.ClientBranchPoint);

    auto& ScopeStack = GetScopeStack(Conversation);
    Conv::DestroyArray(ScopeStack);
    Conv::CopyArray(ScopeStack, Checkpoint.ScopeStack);

    ModifyCurrentConversationNode(Conversation, *BranchPoint);
    Conv::Free(BranchPoint);
}

static void ModifyCurrentConversationNode(UConversationInstance* Conversation, const FConversationBranchPoint& NewBranchPoint)
{
    auto NewBranchPointCopy = Conv::Allocate<FConversationBranchPoint>();
    Conv::Copy(*NewBranchPointCopy, NewBranchPoint);

    auto& CurrentBranchPoint = GetCurrentBranchPoint(Conversation);
    Conv::Reset(CurrentBranchPoint);
    Conv::Copy(CurrentBranchPoint, *NewBranchPointCopy);

    auto& ScopeStack = GetScopeStack(Conversation);
    auto& ReturnScopeStack = NewBranchPointCopy->ReturnScopeStack;

    for (int32 i = 0; i < ReturnScopeStack.Num(); i++)
    {
        ScopeStack.Reserve(1);
        memset(&ScopeStack.Data[ScopeStack.Num()], 0, sizeof(FConversationChoiceReference));
        ScopeStack.Data[ScopeStack.Num()].NodeReference.NodeGUID = ReturnScopeStack.Data[i].NodeGUID;
        ScopeStack.NumElements++;
    }

    Conv::Free(NewBranchPointCopy);

    ProcessCurrentConversationNode(Conversation);
}

static void AddDefaultUserChoice(UConversationInstance* Conversation)
{
    auto DefaultChoice = Conv::Allocate<FClientConversationOptionEntry>();
    auto NameSpace = FString(L"ConversationInstance");
    auto Key = FString(L"ConversationInstance_DefaultText");
    auto SourceString = FString(L"Continue");
    FText OutText{};

    // 23.10: FindTextInLocalizationTable has no SourceString parameter.
    if (UKismetTextLibrary::FindTextInLocalizationTable(NameSpace, Key, &OutText))
        DefaultChoice->ChoiceText = OutText;
    else
    {
        FText::Destroy(&OutText);
        DefaultChoice->ChoiceText = UKismetTextLibrary::Conv_StringToText(SourceString);
    }

    NameSpace.Free();
    Key.Free();
    SourceString.Free();

    DefaultChoice->ChoiceType = EConversationChoiceType::UserChoiceAvailable;
    AddCopy(GetCurrentUserChoices(Conversation), *DefaultChoice);
    Conv::Free(DefaultChoice);
}

static void UpdateNextChoices(UConversationInstance* Conversation, const FConversationContext* Context)
{
    TArray<FConversationBranchPoint> AllChoices;
    auto TaskNode = ResolveNode(Conversation, GetCurrentNodeHandle(Conversation));

    if (TaskNode && TaskNode->IsA(UConversationTaskNode::StaticClass()))
    {
        auto ChoiceContext = Conv::CreateChildContext(Context, (UConversationTaskNode*)TaskNode);
        GenerateNextChoices((UConversationTaskNode*)TaskNode, AllChoices, ChoiceContext);
        Conv::Free(ChoiceContext);
    }

    auto& CurrentUserChoices = GetCurrentUserChoices(Conversation);
    auto& CurrentBranchPoints = GetCurrentBranchPoints(Conversation);

    ResetArray(CurrentUserChoices);
    Conv::DestroyArray(CurrentBranchPoints);

    CurrentBranchPoints = AllChoices;

    for (int32 i = 0; i < CurrentBranchPoints.Num(); i++)
        if (CurrentBranchPoints.Data[i].ClientChoice.ChoiceType != EConversationChoiceType::ServerOnly)
            AddCopy(CurrentUserChoices, CurrentBranchPoints.Data[i].ClientChoice);

    if ((CurrentBranchPoints.Num() > 0 || GetScopeStack(Conversation).Num() > 0) && CurrentUserChoices.Num() == 0)
        AddDefaultUserChoice(Conversation);
}

static void ProcessCurrentConversationNode(UConversationInstance* Conversation)
{
    auto AnonContext = CreateServerContext(Conversation);
    auto CurrentNode = ResolveNode(Conversation, GetCurrentNodeHandle(Conversation));

    if (!CurrentNode || !CurrentNode->IsA(UConversationTaskNode::StaticClass()))
    {
        Conv::Free(AnonContext);
        ServerAbortConversation(Conversation);
        return;
    }

    auto TaskNode = (UConversationTaskNode*)CurrentNode;
    auto Context = Conv::CreateChildContext(AnonContext, TaskNode);
    auto TaskResult = Conv::Allocate<FConversationTaskResult>();

    Conv::Free(AnonContext);
    ExecuteTaskNodeWithSideEffects(TaskNode, Context, TaskResult);

    auto& ScopeStack = GetScopeStack(Conversation);
    auto& ClientBranchPoints = GetClientBranchPoints(Conversation);

    if (ScopeStack.Num() > 0 && Conv::GuidEquals(ScopeStack.Data[ScopeStack.Num() - 1].NodeReference.NodeGUID, TaskNode->Compiled_NodeGUID))
    {
        Conv::Destroy(ScopeStack.Data[ScopeStack.Num() - 1]);
        ScopeStack.NumElements--;
    }

    UpdateNextChoices(Conversation, Context);

    switch (TaskResult->Type)
    {
    case EConversationTaskResultType::AbortConversation:
        ServerAbortConversation(Conversation);
        break;
    case EConversationTaskResultType::AdvanceConversation:
    {
        auto AnyRequest = Conv::Allocate<FAdvanceConversationRequest>();
        ServerAdvanceConversation(Conversation, *AnyRequest);
        Conv::Free(AnyRequest);
        break;
    }
    case EConversationTaskResultType::AdvanceConversationWithChoice:
        ModifyCurrentConversationNode(Conversation, TaskResult->AdvanceToChoice.Choice);
        break;
    case EConversationTaskResultType::PauseConversationAndSendClientChoices:
    {
        auto LastMessage = Conv::Allocate<FClientConversationMessagePayload>();

        Conv::Copy(LastMessage->message, TaskResult->message);
        Conv::CopyArray(LastMessage->Options, GetCurrentUserChoices(Conversation));
        LastMessage->CurrentNode.NodeGUID = GetCurrentNodeHandle(Conversation).NodeGUID;
        Conv::Copy(LastMessage->Participants, Conversation->Participants);

        PushClientBranchPoint(Conversation);

        for (int32 i = 0; i < LastMessage->Participants.List.Num(); i++)
            if (auto ParticipantComponent = FindFor(LastMessage->Participants.List.Data[i].Actor))
                SendClientConversationMessage(ParticipantComponent, Context, *LastMessage);

        Conv::Free(LastMessage);
        break;
    }
    case EConversationTaskResultType::ReturnToLastClientChoice:
        if (ClientBranchPoints.Num() > 1)
        {
            PopClientBranchPoint(Conversation);
            RestoreCheckpoint(Conversation, ClientBranchPoints.Num() - 1);
        }
        break;
    case EConversationTaskResultType::ReturnToCurrentClientChoice:
        if (ClientBranchPoints.Num() > 0)
        {
            auto& Checkpoint = ClientBranchPoints.Data[ClientBranchPoints.Num() - 1];
            auto BranchPoint = Conv::Allocate<FConversationBranchPoint>();
            Conv::Copy(*BranchPoint, Checkpoint.ClientBranchPoint);

            TArray<FConversationChoiceReference> CheckpointScopeStack;
            Conv::CopyArray(CheckpointScopeStack, Checkpoint.ScopeStack);

            PopClientBranchPoint(Conversation);

            Conv::DestroyArray(ScopeStack);
            ScopeStack = CheckpointScopeStack;

            ModifyCurrentConversationNode(Conversation, *BranchPoint);
            Conv::Free(BranchPoint);
        }
        break;
    case EConversationTaskResultType::ReturnToConversationStart:
    {
        auto EntryStartPointGameplayTagCache = GetStartingEntryGameplayTag(Conversation);
        auto StartingBranchPointCache = Conv::Allocate<FConversationBranchPoint>();
        Conv::Copy(*StartingBranchPointCache, GetStartingBranchPoint(Conversation));

        ResetConversationProgress(Conversation);

        GetStartingEntryGameplayTag(Conversation) = EntryStartPointGameplayTagCache;
        Conv::Copy(GetStartingBranchPoint(Conversation), *StartingBranchPointCache);

        ModifyCurrentConversationNode(Conversation, *StartingBranchPointCache);
        Conv::Free(StartingBranchPointCache);
        break;
    }
    default:
        break;
    }

    Conv::Free(TaskResult);
    Conv::Free(Context);
}
