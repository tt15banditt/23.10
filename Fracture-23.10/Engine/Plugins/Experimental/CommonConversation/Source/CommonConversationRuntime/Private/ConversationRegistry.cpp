#include "pch.h"
#include "Shared.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationHelpers.h"
#include "Engine/Plugins/Experimental/CommonConversation/Source/CommonConversationRuntime/Public/ConversationRegistry.h"

static UObject* CachedWorld = nullptr;
static UConversationRegistry* CachedRegistry = nullptr;

UConversationRegistry* GetFromWorld(UObject* World)
{
    if (!World)
        return nullptr;

    if (CachedWorld == World && CachedRegistry)
        return CachedRegistry;

    CachedWorld = World;
    CachedRegistry = (UConversationRegistry*)USubsystemBlueprintLibrary::GetWorldSubsystem(World, UConversationRegistry::StaticClass());

    return CachedRegistry;
}

/* Fallback for the registry internals: every loaded UConversationDatabase, rescanned when GObjects grew since the last scan. */
static const std::vector<UConversationDatabase*>& GetConversationDatabases(bool bRescan)
{
    static std::vector<UConversationDatabase*> Databases;
    static int32 ScannedObjects = -1;

    if (ScannedObjects >= 0 && (!bRescan || ScannedObjects == UObject::GObjects->Num()))
        return Databases;

    Databases.clear();
    ScannedObjects = UObject::GObjects->Num();

    for (int32 i = 0; i < ScannedObjects; i++)
    {
        auto Object = UObject::GObjects->GetByIndex(i);

        if (Object && !Object->IsDefaultObject() && Object->IsA(UConversationDatabase::StaticClass()))
            Databases.push_back((UConversationDatabase*)Object);
    }

    return Databases;
}

static UConversationNode* FindNodeInDatabase(UConversationDatabase* Graph, const FGuid& NodeGUID)
{
    for (auto& Entry : Graph->ReachableNodeMap)
        if (Conv::GuidEquals(Entry.Key(), NodeGUID))
            return Entry.Value();

    return nullptr;
}

static UConversationNode* TryGetRuntimeNodeFromGUID(UConversationRegistry* Registry, const FGuid& NodeGUID, UConversationDatabase* Graph)
{
    static auto TryGetRuntimeNodeFromGUID = NativeFn<UConversationNode* (*)(UConversationRegistry*, const FGuid*, UConversationDatabase*)>(Native::Plugins::ConversationRegistry_TryGetRuntimeNodeFromGUID);

    if (TryGetRuntimeNodeFromGUID)
        return TryGetRuntimeNodeFromGUID(Registry, &NodeGUID, Graph);

    if (!Conv::IsValidGuid(NodeGUID))
        return nullptr;

    if (Graph)
        return FindNodeInDatabase(Graph, NodeGUID);

    for (int32 Pass = 0; Pass < 2; Pass++)
        for (auto Database : GetConversationDatabases(Pass == 1))
            if (auto Node = FindNodeInDatabase(Database, NodeGUID))
                return Node;

    return nullptr;
}

UConversationNode* GetRuntimeNodeFromGUID(UConversationRegistry* Registry, const FGuid& NodeGUID, UConversationDatabase* Graph)
{
    if (!Conv::IsValidGuid(NodeGUID))
        return nullptr;

    return TryGetRuntimeNodeFromGUID(Registry, NodeGUID, Graph);
}

static void AppendOutputLinkGUIDs(UConversationRegistry* Registry, TArray<FGuid>& Result, const FGuid& SourceGUID, UConversationDatabase* Graph)
{
    auto SourceNode = GetRuntimeNodeFromGUID(Registry, SourceGUID, Graph);

    if (!SourceNode || !SourceNode->IsA(UConversationNodeWithLinks::StaticClass()))
        return;

    auto& OutputConnections = ((UConversationNodeWithLinks*)SourceNode)->OutputConnections;

    for (int32 i = 0; i < OutputConnections.Num(); i++)
        Result.Add(OutputConnections.Data[i]);
}

static bool AppendEntryPointLinks(UConversationRegistry* Registry, TArray<FGuid>& Result, UConversationDatabase* Graph, const FGameplayTag& EntryPoint)
{
    auto& EntryTags = Graph->EntryTags;

    for (int32 i = 0; i < EntryTags.Num(); i++)
    {
        auto& EntryList = EntryTags.Data[i];

        if (EntryList.EntryTag.TagName != EntryPoint.TagName)
            continue;

        for (int32 j = 0; j < EntryList.DestinationList.Num(); j++)
            AppendOutputLinkGUIDs(Registry, Result, EntryList.DestinationList.Data[j], Graph);

        return true;
    }

    return false;
}

void GetOutputLinkGUIDs(UConversationRegistry* Registry, TArray<FGuid>& Result, UConversationDatabase* Graph, const FGameplayTag& EntryPoint)
{
    if (Graph)
    {
        AppendEntryPointLinks(Registry, Result, Graph, EntryPoint);
        return;
    }

    if constexpr (Member::Plugins::ConversationRegistry_EntryTagToEntryList != 0)
    {
        TryGetRuntimeNodeFromGUID(Registry, FGuid{}, nullptr);

        auto& EntryTagToEntryList = *(TMap<FGameplayTag, TArray<FGuid>>*)(uint64(Registry) + Member::Plugins::ConversationRegistry_EntryTagToEntryList);

        for (auto& Entry : EntryTagToEntryList)
        {
            if (Entry.Key().TagName != EntryPoint.TagName)
                continue;

            for (int32 i = 0; i < Entry.Value().Num(); i++)
                AppendOutputLinkGUIDs(Registry, Result, Entry.Value().Data[i], nullptr);

            break;
        }

        return;
    }

    // 23.10 fallback: gather the entry point from every loaded conversation database.
    auto bFound = false;

    for (auto Database : GetConversationDatabases(false))
        bFound |= AppendEntryPointLinks(Registry, Result, Database, EntryPoint);

    if (!bFound)
        for (auto Database : GetConversationDatabases(true))
            AppendEntryPointLinks(Registry, Result, Database, EntryPoint);
}
