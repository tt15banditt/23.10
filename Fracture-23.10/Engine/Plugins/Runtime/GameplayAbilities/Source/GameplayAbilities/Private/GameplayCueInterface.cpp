#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Runtime/GameplayAbilities/Source/GameplayAbilities/Public/GameplayCueInterface.h"

static uint8* SetNum(FMinimalGameplayCueReplicationProxy* Proxy, uint32 InlineOffset, uint32 NumOffset, int32 ElementSize, int32 NewNum)
{
    auto Base = (uint8*)Proxy;
    auto& SecondaryData = *(uint8**)(Base + NumOffset - 8);
    auto& ArrayNum = *(int32*)(Base + NumOffset);
    auto& ArrayMax = *(int32*)(Base + NumOffset + 4);

    if (NewNum > ArrayMax)
    {
        SecondaryData = (uint8*)FMemory::Realloc(SecondaryData, uint64(NewNum) * ElementSize);
        ArrayMax = NewNum;
    }

    ArrayNum = NewNum;

    return SecondaryData ? SecondaryData : Base + InlineOffset;
}

bool PreReplication(FMinimalGameplayCueReplicationProxy* Proxy, FActiveGameplayCueContainer& SourceContainer)
{
    // The proxy internals have no UPROPERTY; without the offsets nothing is replicated through the minimal proxy.
    if constexpr (Member::Plugins::MinimalCueProxy_LastSourceArrayReplicationKey == 0 || Member::Plugins::MinimalCueProxy_ReplicatedTagsNum == 0 || Member::Plugins::MinimalCueProxy_ReplicatedLocationsNum == 0)
        return false;
    else
    {
        auto& LastSourceArrayReplicationKey = *(int32*)(uint64(Proxy) + Member::Plugins::MinimalCueProxy_LastSourceArrayReplicationKey);

        if (LastSourceArrayReplicationKey == SourceContainer.ArrayReplicationKey)
            return false;

        LastSourceArrayReplicationKey = SourceContainer.ArrayReplicationKey;

        auto& GameplayCues = SourceContainer.GameplayCues;
        auto ReplicatedTags = (FGameplayTag*)SetNum(Proxy, Member::Plugins::MinimalCueProxy_ReplicatedTagsInline, Member::Plugins::MinimalCueProxy_ReplicatedTagsNum, sizeof(FGameplayTag), GameplayCues.Num());
        auto ReplicatedLocations = (FVector*)SetNum(Proxy, Member::Plugins::MinimalCueProxy_ReplicatedLocationsInline, Member::Plugins::MinimalCueProxy_ReplicatedLocationsNum, sizeof(FVector), GameplayCues.Num());

        for (int32 i = 0; i < GameplayCues.Num(); i++)
        {
            auto& Parameters = GameplayCues[i].Parameters;

            ReplicatedTags[i] = GameplayCues[i].GameplayCueTag;
            ReplicatedLocations[i] = Parameters.bReplicateLocationWhenUsingMinimalRepProxy ? (FVector)Parameters.Location : FVector();
        }

        return true;
    }
}
