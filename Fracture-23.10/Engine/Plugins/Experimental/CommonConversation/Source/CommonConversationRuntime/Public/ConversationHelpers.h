#pragma once
#include "pch.h"

/*
* Struct helpers for the CommonConversationRuntime script structs. The 32.11 SDK had these hand-added as
* members (Allocate / CopyFrom / Destroy / ...); the 23.10 SDK is untouched, so they live here as free functions.
*/
namespace Conv
{
    // Declared up front so the array templates below find every overload.
    inline void Destroy(FConversationNodeParameterPair& Pair);
    inline void Destroy(FConversationNodeHandle& Handle);
    inline void Destroy(FConversationParticipants& Participants);
    inline void Destroy(FClientConversationMessage& Message);
    inline void Destroy(FConversationChoiceReference& Choice);
    inline void Destroy(FClientConversationOptionEntry& Entry);
    inline void Destroy(FClientConversationMessagePayload& Payload);
    inline void Destroy(FAdvanceConversationRequest& Request);
    inline void Destroy(FConversationTaskResult& Result);
    inline void Destroy(FConversationBranchPoint& BranchPoint);
    inline void Destroy(FConversationContext& Context);
    inline void Copy(FConversationNodeParameterPair& Dest, const FConversationNodeParameterPair& Source);
    inline void Copy(FConversationNodeHandle& Dest, const FConversationNodeHandle& Source);
    inline void Copy(FConversationParticipants& Dest, const FConversationParticipants& Source);
    inline void Copy(FClientConversationMessage& Dest, const FClientConversationMessage& Source);
    inline void Copy(FConversationChoiceReference& Dest, const FConversationChoiceReference& Source);
    inline void Copy(FClientConversationOptionEntry& Dest, const FClientConversationOptionEntry& Source);
    inline void Copy(FClientConversationMessagePayload& Dest, const FClientConversationMessagePayload& Source);
    inline void Copy(FAdvanceConversationRequest& Dest, const FAdvanceConversationRequest& Source);
    inline void Copy(FConversationBranchPoint& Dest, const FConversationBranchPoint& Source);
    inline bool IsIdentical(const FConversationNodeParameterPair& Left, const FConversationNodeParameterPair& Right);
    inline bool IsIdentical(const FConversationNodeHandle& Left, const FConversationNodeHandle& Right);
    inline bool IsIdentical(const FConversationChoiceReference& Left, const FConversationChoiceReference& Right);
    inline bool IsIdentical(const FClientConversationOptionEntry& Left, const FClientConversationOptionEntry& Right);

    inline bool GuidEquals(const FGuid& Left, const FGuid& Right)
    {
        return Left.A == Right.A && Left.B == Right.B && Left.C == Right.C && Left.D == Right.D;
    }

    inline bool IsValidGuid(const FGuid& Guid)
    {
        return (Guid.A | Guid.B | Guid.C | Guid.D) != 0;
    }

    inline FString CopyString(const FString& Source)
    {
        return Source.Data && Source.Num() > 0 ? FString(Source.CStr()) : FString();
    }

    inline bool AreStringsIdentical(const FString& Left, const FString& Right)
    {
        auto LeftString = Left.Data && Left.Num() > 0 ? Left.CStr() : L"";
        auto RightString = Right.Data && Right.Num() > 0 ? Right.CStr() : L"";

        return wcscmp(LeftString, RightString) == 0;
    }

    // ---------------------------------------------------------------- Destroy

    inline void Destroy(FConversationNodeParameterPair& Pair)
    {
        Pair.Name.Free();
        Pair.Value.Free();
    }

    inline void Destroy(FConversationNodeHandle&) {}

    inline void Destroy(FConversationParticipants& Participants)
    {
        Participants.List.Free();
    }

    template <typename T>
    inline void DestroyArray(TArray<T>& Array)
    {
        for (int32 i = 0; i < Array.Num(); i++)
            Destroy(Array.Data[i]);

        Array.Free();
    }

    inline void Destroy(FClientConversationMessage& Message)
    {
        FText::Destroy(&Message.ParticipantDisplayName);
        FText::Destroy(&Message.Text);
        DestroyArray(Message.MetadataParameters);
    }

    inline void Destroy(FConversationChoiceReference& Choice)
    {
        DestroyArray(Choice.NodeParameters);
    }

    inline void Destroy(FClientConversationOptionEntry& Entry)
    {
        FText::Destroy(&Entry.ChoiceText);
        Entry.ChoiceTags.GameplayTags.Free();
        Entry.ChoiceTags.ParentTags.Free();
        Destroy(Entry.ChoiceReference);
        DestroyArray(Entry.ExtraData);
    }

    inline void Destroy(FClientConversationMessagePayload& Payload)
    {
        Destroy(Payload.message);
        Destroy(Payload.Participants);
        DestroyArray(Payload.Options);
    }

    inline void Destroy(FAdvanceConversationRequest& Request)
    {
        Destroy(Request.Choice);
        DestroyArray(Request.UserParameters);
    }

    inline void Destroy(FConversationTaskResult& Result)
    {
        Destroy(Result.AdvanceToChoice);
        Destroy(Result.message);
        Result.Type = EConversationTaskResultType::Invalid;
    }

    inline void Destroy(FConversationBranchPoint& BranchPoint)
    {
        BranchPoint.ReturnScopeStack.Free();
        Destroy(BranchPoint.ClientChoice);
    }

    inline void Destroy(FConversationContext& Context)
    {
        Context.ReturnScopeStack.Free();
    }

    // ---------------------------------------------------------------- Allocate / Free

    template <typename T>
    inline T* Allocate()
    {
        auto Struct = static_cast<T*>(FMemory::Malloc(sizeof(T)));
        memset(Struct, 0, sizeof(T));

        return Struct;
    }

    template <typename T>
    inline void Free(T* Struct)
    {
        if (!Struct)
            return;

        Destroy(*Struct);
        FMemory::Free(Struct);
    }

    template <typename T>
    inline void Reset(T& Struct)
    {
        Destroy(Struct);
        memset(&Struct, 0, sizeof(T));
    }

    // ---------------------------------------------------------------- Copy (Dest is expected to be empty / zeroed)

    inline void Copy(FConversationNodeParameterPair& Dest, const FConversationNodeParameterPair& Source)
    {
        Dest.Name = CopyString(Source.Name);
        Dest.Value = CopyString(Source.Value);
    }

    inline void Copy(FConversationNodeHandle& Dest, const FConversationNodeHandle& Source)
    {
        Dest = Source;
    }

    inline void Copy(FConversationParticipants& Dest, const FConversationParticipants& Source)
    {
        Dest.List = TArray<FConversationParticipantEntry>();

        for (int32 i = 0; i < Source.List.Num(); i++)
            Dest.List.Add(Source.List.Data[i]);
    }

    template <typename T>
    inline void CopyArray(TArray<T>& Dest, const TArray<T>& Source)
    {
        Dest = TArray<T>();

        if (Source.Num() <= 0)
            return;

        Dest.Reserve(Source.Num());

        for (int32 i = 0; i < Source.Num(); i++)
        {
            memset(&Dest.Data[i], 0, sizeof(T));
            Copy(Dest.Data[i], Source.Data[i]);
        }

        Dest.NumElements = Source.Num();
    }

    inline void Copy(FClientConversationMessage& Dest, const FClientConversationMessage& Source)
    {
        Dest.SpeakerID = Source.SpeakerID;
        FText::CopyTo(&Dest.ParticipantDisplayName, &Source.ParticipantDisplayName);
        FText::CopyTo(&Dest.Text, &Source.Text);
        CopyArray(Dest.MetadataParameters, Source.MetadataParameters);
    }

    inline void Copy(FConversationChoiceReference& Dest, const FConversationChoiceReference& Source)
    {
        Dest.NodeReference = Source.NodeReference;
        CopyArray(Dest.NodeParameters, Source.NodeParameters);
    }

    inline void CopyTags(FGameplayTagContainer& Dest, const FGameplayTagContainer& Source)
    {
        Dest.GameplayTags = TArray<FGameplayTag>();
        Dest.ParentTags = TArray<FGameplayTag>();

        for (int32 i = 0; i < Source.GameplayTags.Num(); i++)
            Dest.GameplayTags.Add(Source.GameplayTags.Data[i]);

        for (int32 i = 0; i < Source.ParentTags.Num(); i++)
            Dest.ParentTags.Add(Source.ParentTags.Data[i]);
    }

    inline void Copy(FClientConversationOptionEntry& Dest, const FClientConversationOptionEntry& Source)
    {
        FText::CopyTo(&Dest.ChoiceText, &Source.ChoiceText);
        CopyTags(Dest.ChoiceTags, Source.ChoiceTags);
        Dest.ChoiceType = Source.ChoiceType;
        Copy(Dest.ChoiceReference, Source.ChoiceReference);
        CopyArray(Dest.ExtraData, Source.ExtraData);
    }

    inline void Copy(FClientConversationMessagePayload& Dest, const FClientConversationMessagePayload& Source)
    {
        Copy(Dest.message, Source.message);
        Copy(Dest.Participants, Source.Participants);
        Dest.CurrentNode = Source.CurrentNode;
        CopyArray(Dest.Options, Source.Options);
    }

    inline void Copy(FAdvanceConversationRequest& Dest, const FAdvanceConversationRequest& Source)
    {
        Copy(Dest.Choice, Source.Choice);
        CopyArray(Dest.UserParameters, Source.UserParameters);
    }

    inline void Copy(FConversationBranchPoint& Dest, const FConversationBranchPoint& Source)
    {
        CopyArray(Dest.ReturnScopeStack, Source.ReturnScopeStack);
        Copy(Dest.ClientChoice, Source.ClientChoice);
    }

    // ---------------------------------------------------------------- Compare

    inline bool IsIdentical(const FConversationNodeParameterPair& Left, const FConversationNodeParameterPair& Right)
    {
        return AreStringsIdentical(Left.Name, Right.Name) && AreStringsIdentical(Left.Value, Right.Value);
    }

    inline bool IsIdentical(const FConversationNodeHandle& Left, const FConversationNodeHandle& Right)
    {
        return GuidEquals(Left.NodeGUID, Right.NodeGUID);
    }

    template <typename T>
    inline bool AreArraysIdentical(const TArray<T>& Left, const TArray<T>& Right)
    {
        if (Left.Num() != Right.Num())
            return false;

        for (int32 i = 0; i < Left.Num(); i++)
            if (!IsIdentical(Left.Data[i], Right.Data[i]))
                return false;

        return true;
    }

    inline bool IsIdentical(const FConversationChoiceReference& Left, const FConversationChoiceReference& Right)
    {
        return IsIdentical(Left.NodeReference, Right.NodeReference) && AreArraysIdentical(Left.NodeParameters, Right.NodeParameters);
    }

    inline bool IsIdentical(const FClientConversationOptionEntry& Left, const FClientConversationOptionEntry& Right)
    {
        if (Left.ChoiceText.TextData != Right.ChoiceText.TextData || Left.ChoiceTags.GameplayTags.Num() != Right.ChoiceTags.GameplayTags.Num())
            return false;

        for (int32 i = 0; i < Right.ChoiceTags.GameplayTags.Num(); i++)
        {
            bool bFound = false;

            for (int32 x = 0; x < Left.ChoiceTags.GameplayTags.Num() && !bFound; x++)
                bFound = Left.ChoiceTags.GameplayTags.Data[x].TagName == Right.ChoiceTags.GameplayTags.Data[i].TagName;

            if (!bFound)
                return false;
        }

        return Left.ChoiceType == Right.ChoiceType && IsIdentical(Left.ChoiceReference, Right.ChoiceReference) && AreArraysIdentical(Left.ExtraData, Right.ExtraData);
    }

    // ---------------------------------------------------------------- Misc struct behaviour

    inline bool IsValid(const FConversationNodeHandle& Handle)
    {
        return IsValidGuid(Handle.NodeGUID);
    }

    inline bool IsValid(const FConversationChoiceReference& Choice)
    {
        return IsValid(Choice.NodeReference);
    }

    inline bool IsChoiceAvailable(const FClientConversationOptionEntry& Entry)
    {
        return Entry.ChoiceType != EConversationChoiceType::UserChoiceUnavailable;
    }

    inline bool CanConversationContinue(const FConversationTaskResult& Result)
    {
        return Result.Type >= EConversationTaskResultType::AdvanceConversation;
    }

    inline void SetResult(FConversationTaskResult& Result, EConversationTaskResultType NewType, const FAdvanceConversationRequest* NewChoice = nullptr, const FClientConversationMessage* NewMessage = nullptr)
    {
        Reset(Result);
        Result.Type = NewType;

        if (NewChoice)
            Copy(Result.AdvanceToChoice, *NewChoice);

        if (NewMessage)
            Copy(Result.message, *NewMessage);
    }

    inline FString* FindValue(const TArray<FConversationNodeParameterPair>& Array, const wchar_t* Key)
    {
        for (int32 i = 0; i < Array.Num(); i++)
            if (Array.Data[i].Name.Data && Array.Data[i].Name.Num() > 0 && _wcsicmp(Array.Data[i].Name.CStr(), Key) == 0)
                return &Array.Data[i].Value;

        return nullptr;
    }

    inline FConversationParticipantEntry* GetParticipant(const FConversationParticipants& Participants, const FGameplayTag& ParticipantID)
    {
        for (int32 i = 0; i < Participants.List.Num(); i++)
            if (Participants.List.Data[i].ParticipantID.TagName == ParticipantID.TagName)
                return &Participants.List.Data[i];

        return nullptr;
    }

    // ---------------------------------------------------------------- FConversationContext (23.10 has bServer only, no bClient)

    inline FConversationContext* CreateServerContext(UConversationInstance* InActiveConversation, UConversationTaskNode* InTaskBeingConsidered, UConversationRegistry* InConversationRegistry)
    {
        auto Context = Allocate<FConversationContext>();
        Context->ActiveConversation = InActiveConversation;
        Context->TaskBeingConsidered = InTaskBeingConsidered;
        Context->ConversationRegistry = InConversationRegistry;
        Context->bServer = true;

        return Context;
    }

    inline FConversationContext* CreateChildContext(const FConversationContext* Parent, UConversationTaskNode* NewTaskBeingConsidered)
    {
        auto Context = Allocate<FConversationContext>();
        memcpy(Context, Parent, sizeof(FConversationContext));
        Context->ReturnScopeStack = TArray<FConversationNodeHandle>();

        for (int32 i = 0; i < Parent->ReturnScopeStack.Num(); i++)
            Context->ReturnScopeStack.Add(Parent->ReturnScopeStack.Data[i]);

        Context->TaskBeingConsidered = NewTaskBeingConsidered;

        return Context;
    }

    inline FConversationContext* CreateReturnScopeContext(const FConversationContext* Parent, const FGuid& NewReturnScope)
    {
        auto Context = CreateChildContext(Parent, Parent->TaskBeingConsidered);
        Context->ReturnScopeStack.Add(*reinterpret_cast<const FConversationNodeHandle*>(&NewReturnScope));

        return Context;
    }

    /*
    * Temporary buffer for an FFrame parameter. Without Offsets::Step / StepExplicitProperty the 23.10 SDK copies
    * the parameter shallowly, so the copy is only destroyed when a native Step made a deep copy.
    */
    template <typename T>
    struct TStepTemp
    {
        T* Temp = Allocate<T>();
        bool bDeepCopy = false;

        TStepTemp() = default;
        TStepTemp(const TStepTemp&) = delete;
        TStepTemp& operator=(const TStepTemp&) = delete;

        T& StepRef(FFrame& Stack)
        {
            bDeepCopy = Stack.Code ? Offsets::Step != 0 : Offsets::StepExplicitProperty != 0;
            return Stack.StepCompiledInRef(Temp);
        }

        T& StepValue(FFrame& Stack)
        {
            bDeepCopy = Stack.Code ? Offsets::Step != 0 : Offsets::StepExplicitProperty != 0;
            Stack.StepCompiledIn(Temp);
            return *Temp;
        }

        ~TStepTemp()
        {
            if (bDeepCopy)
                Destroy(*Temp);

            FMemory::Free(Temp);
        }
    };

    /* Snapshot of an FFrame's parameter cursor, to read the parameters and then hand the untouched frame to the original exec. */
    struct FFrameCursor
    {
        uint8* Code;
        FField* PropertyChainForCompiledIn;

        explicit FFrameCursor(FFrame& Stack) : Code(Stack.Code), PropertyChainForCompiledIn(Stack.PropertyChainForCompiledIn) {}

        void Restore(FFrame& Stack) const
        {
            Stack.Code = Code;
            Stack.PropertyChainForCompiledIn = PropertyChainForCompiledIn;
        }
    };
}
