#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteAI/Public/AI/Navigation/AthenaNavSystem.h"
#include <fstream>
#include <share.h>

INIT_MODULE(UAthenaNavSystem);
INIT_TICKER(UAthenaNavSystem);

static void (*RemoveNavigationLocksOG)(UAthenaNavSystem*);

static std::fstream CacheStream;
static int64 CacheSize = 0;
static uint32 FortniteMainVersion[10] = {};
static void* CustomVersions[2] = {};
static void* ArchiveVTable[0x60] = {};
static uint64 Archive[8] = {};
std::vector<std::pair<std::wstring, int32>> CachedAreas;
static std::vector<uint64> CachedLinks;

// 23.10: the nav cache needs every recast offset below; until all are known the engine builds the navmesh itself
static constexpr bool bNavCacheSupported = Native::FortniteAI::RecastNavMeshDataChunk_Serialize && Native::FortniteAI::RecastNavMeshDataChunk_AttachTiles &&
                                           Native::FortniteAI::RecastNavMesh_MarkEmptyTileCacheLayers && Native::FortniteAI::RecastNavMesh_OnNavAreaEvent &&
                                           Native::FortniteAI::FortniteMainVersionGuid && Member::FortniteAI::RecastNavMesh_GenerationParams && Member::FortniteAI::RecastNavMesh_TileParams &&
                                           Member::FortniteAI::NavigationData_Generator && Member::FortniteAI::RecastNavMesh_Impl && Member::FortniteAI::NavigationSystem_CustomLinks &&
                                           Member::FortniteAI::NavigationSystem_InitialLockFlags && Member::FortniteAI::NavDataChunk_NavigationDataName &&
                                           Member::FortniteAI::RecastNavMeshDataChunk_NumTiles && VFT::FortniteAI::RecastNavMesh_OnTilesAttached && VFT::FortniteAI::RecastNavMesh_BuildChunk &&
                                           VFT::FortniteAI::NavDataGenerator_RebuildAll && VFT::FortniteAI::NavDataGenerator_CancelBuild && VFT::FortniteAI::Archive_GetCustomVersions &&
                                           VFT::FortniteAI::Archive_Serialize;

static FILE* NavDiagFile = nullptr;

static void NavDiag(const char* Format, ...)
{
    if (!NavDiagFile)
    {
        wchar_t LocalAppData[MAX_PATH];

        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", LocalAppData, MAX_PATH))
            return;

        NavDiagFile = _wfsopen((std::wstring(LocalAppData) + L"\\FortniteGame\\Saved\\RemixNavDiag.log").c_str(), L"a", _SH_DENYNO);

        if (!NavDiagFile)
            return;
    }

    SYSTEMTIME Now;
    va_list Args;

    GetLocalTime(&Now);
    fprintf(NavDiagFile, "[%02d:%02d:%02d.%03d pid %lu] ", Now.wHour, Now.wMinute, Now.wSecond, Now.wMilliseconds, GetCurrentProcessId());
    va_start(Args, Format);
    vfprintf(NavDiagFile, Format, Args);
    va_end(Args);
    fputc('\n', NavDiagFile);
    fflush(NavDiagFile);
}

static void ArchiveSerialize(void* Ar, void* Data, int64 Length)
{
    if (!(Archive[5] & 1))
        CacheStream.write((char*)Data, Length);
    else if (!CacheStream.read((char*)Data, Length))
        memset(Data, 0, Length);
}

static void* GetCustomVersions(void* Ar)
{
    return CustomVersions;
}

template <typename T>
static void Serialize(T& Value)
{
    ArchiveSerialize(Archive, &Value, sizeof(T));
}

static bool CanRead(uint64 Bytes)
{
    if (!(Archive[5] & 1) || (CacheStream && Bytes <= uint64(CacheSize - int64(CacheStream.tellg()))))
        return true;

    CacheStream.setstate(std::ios::failbit);

    return false;
}

static void Serialize(std::vector<uint64>& Values)
{
    auto Num = uint32(Values.size());

    Serialize(Num);

    if (!CanRead(uint64(Num) * sizeof(uint64)))
        Num = 0;

    Values.resize(Num);
    ArchiveSerialize(Archive, Values.data(), Num * sizeof(uint64));
}

static void Serialize(std::vector<std::pair<std::wstring, int32>>& Areas)
{
    auto Num = uint32(Areas.size());

    Serialize(Num);

    if (!CanRead(uint64(Num) * (sizeof(uint32) + sizeof(int32))))
        Num = 0;

    Areas.resize(Num);

    for (auto& [Name, Id] : Areas)
    {
        auto Length = uint32(Name.size());

        Serialize(Length);

        if (!CanRead(uint64(Length) * sizeof(wchar_t)))
            Length = 0;

        Name.resize(Length);
        ArchiveSerialize(Archive, Name.data(), Length * sizeof(wchar_t));
        Serialize(Id);
    }
}

static bool SerializeHeader(uint32 Stamp, uint8 (&Params)[0x7C], std::vector<std::pair<std::wstring, int32>>& Areas, std::vector<uint64>& Links, std::vector<uint64>& Columns, int32& Version, int64& PayloadSize)
{
    uint32 Magic = 0x31434E52;
    auto SavedStamp = Stamp;
    uint8 SavedParams[0x7C];

    memcpy(SavedParams, Params, sizeof(SavedParams));

    Serialize(Magic);
    Serialize(SavedStamp);
    Serialize(SavedParams);

    if (!CacheStream || Magic != 0x31434E52 || SavedStamp != Stamp || memcmp(SavedParams, Params, sizeof(SavedParams)))
        return false;

    Serialize(Areas);
    Serialize(Links);
    Serialize(Columns);
    Serialize(Version);
    Serialize(PayloadSize);

    return bool(CacheStream);
}

static bool OpenCache(const std::wstring& Path, bool bLoading)
{
    CacheStream.clear();
    CacheStream.open(Path, std::ios::binary | (bLoading ? std::ios::in | std::ios::ate : std::ios::out | std::ios::trunc));
    Archive[5] = bLoading ? 1 : 4;

    if (bLoading)
    {
        CacheSize = int64(CacheStream.tellg());
        CacheStream.seekg(0);
    }

    return CacheStream.is_open();
}

static std::wstring GetCachePath()
{
    auto World = UWorld::GetWorld();
    auto GameState = (AFortGameStateAthena*)World->GameState;
    auto Playlist = GameState ? GameState->CurrentPlaylistInfo.BasePlaylist : nullptr;
    auto NavSystem = (UNavigationSystemV1*)World->NavigationSystem;
    auto MapName = World->Name.GetRawString();
    wchar_t ModulePath[MAX_PATH];
    HMODULE Module = nullptr;

    if (!Playlist || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&GetCachePath, &Module) || !GetModuleFileNameW(Module, ModulePath, MAX_PATH))
        return std::wstring();

    TArray<ANavMeshBoundsVolume*> Volumes;
    GetAll<ANavMeshBoundsVolume>(Volumes);

    for (auto Volume : Volumes)
    {
        if (Volume && NavSystem && (*(uint32*)&Volume->SupportedAgents & *(uint32*)&NavSystem->SupportedAgentsMask) && Volume->Outer && Volume->Outer->Outer)
        {
            MapName = Volume->Outer->Outer->Name.GetRawString();
            break;
        }
    }

    Volumes.Free();

    auto Name = MapName + "_" + Playlist->PlaylistName.GetRawString() + ".bin";

    auto Folder = std::wstring(ModulePath);

    return Folder.substr(0, Folder.rfind(L'\\')) + L"\\RemixNavCache_" + std::wstring(Name.begin(), Name.end());
}

static void GetParams(ARecastNavMesh* NavMesh, uint8 (&Params)[0x7C])
{
    memcpy(Params, (void*)(uint64(NavMesh) + Member::FortniteAI::RecastNavMesh_GenerationParams), 0x54);
    memcpy(Params + 0x54, (void*)(uint64(NavMesh) + Member::FortniteAI::RecastNavMesh_TileParams), 0x28);
}

static uint32 GetImageStamp()
{
    return ((PIMAGE_NT_HEADERS)(ImageBase + ((PIMAGE_DOS_HEADER)ImageBase)->e_lfanew))->FileHeader.TimeDateStamp;
}

template <typename F>
static void ForEachSetElement(uint64 Set, F Callback)
{
    auto Data = *(uint8**)Set;
    auto Bits = *(uint32**)(Set + 0x20) ? *(uint32**)(Set + 0x20) : (uint32*)(Set + 0x10);

    for (int32 i = 0; i < *(int32*)(Set + 0x8); i++)
    {
        if (Bits[i / 32] & (1u << (i % 32)))
            Callback(Data + i * 0x20);
    }
}

static std::vector<std::pair<std::wstring, int32>> GetAreas(ARecastNavMesh* NavMesh)
{
    std::vector<std::pair<std::wstring, int32>> Areas;

    for (auto& Area : NavMesh->SupportedAreas)
        Areas.push_back({ Area.AreaClassName.ToWString(), Area.AreaID });

    return Areas;
}

int32 FindCachedAreaId(const std::wstring& Name)
{
    for (auto& [CachedName, AreaId] : CachedAreas)
    {
        if (CachedName == Name)
            return AreaId;
    }

    return -1;
}

bool IsAreaIdUsed(ARecastNavMesh* NavMesh, int32 AreaId)
{
    for (auto& Area : NavMesh->SupportedAreas)
    {
        if (Area.AreaID == AreaId)
            return true;
    }

    return false;
}

static bool HasCachedAreaNames(ARecastNavMesh* NavMesh)
{
    for (auto& Area : NavMesh->SupportedAreas)
    {
        if (FindCachedAreaId(Area.AreaClassName.ToWString()) < 0)
            return false;
    }

    return true;
}

static void RemapAreas(ARecastNavMesh* NavMesh)
{
    static auto OnNavAreaEvent = NativeFn<void (*)(ARecastNavMesh*, const UClass*, int32)>(Native::FortniteAI::RecastNavMesh_OnNavAreaEvent);

    std::vector<const UClass*> Classes;

    for (auto& Area : NavMesh->SupportedAreas)
    {
        if (Area.AreaClass && FindCachedAreaId(Area.AreaClassName.ToWString()) != Area.AreaID)
            Classes.push_back(Area.AreaClass);
    }

    for (auto Class : Classes)
        OnNavAreaEvent(NavMesh, Class, 1);

    for (auto Class : Classes)
        OnNavAreaEvent(NavMesh, Class, 0);
}

static std::vector<uint64> GetLinks(UNavigationSystemV1* NavSystem)
{
    std::vector<uint64> Links;

    ForEachSetElement(uint64(NavSystem) + Member::FortniteAI::NavigationSystem_CustomLinks, [&](uint8* Element) { Links.push_back(*(uint64*)Element); });

    return Links;
}

template <typename T>
static bool IsSubset(const std::vector<T>& Runtime, const std::vector<T>& Saved, bool bExact)
{
    if (bExact && Runtime.size() != Saved.size())
        return false;

    for (auto& Entry : Runtime)
    {
        if (std::find(Saved.begin(), Saved.end(), Entry) == Saved.end())
            return false;
    }

    return true;
}

static void RebuildAll(ARecastNavMesh* NavMesh)
{
    auto Generator = *(void**)(uint64(NavMesh) + Member::FortniteAI::NavigationData_Generator);

    ((void (*)(void*))(*(void***)Generator)[VFT::FortniteAI::NavDataGenerator_RebuildAll])(Generator);
}

static bool AttachCache(UNavigationSystemV1* NavSystem, ARecastNavMesh* NavMesh)
{
    static auto SerializeRecastData = NativeFn<void (*)(UObject*, void*, int32)>(Native::FortniteAI::RecastNavMeshDataChunk_Serialize);
    static auto AttachTiles = NativeFn<TArray<uint64>* (*)(UObject*, TArray<uint64>*, ARecastNavMesh*, bool, bool)>(Native::FortniteAI::RecastNavMeshDataChunk_AttachTiles);
    static auto MarkEmptyTileCacheLayers = NativeFn<void (*)(ARecastNavMesh*, int32, int32)>(Native::FortniteAI::RecastNavMesh_MarkEmptyTileCacheLayers);

    auto Path = GetCachePath();

    auto bImpl = *(void**)(uint64(NavMesh) + Member::FortniteAI::RecastNavMesh_Impl) != nullptr;
    auto bOpen = !Path.empty() && bImpl && OpenCache(Path, true);

    NavDiag("ATTACH path %ls impl %d open %d size %lld", Path.c_str(), int(bImpl), int(bOpen), bOpen ? CacheSize : -1ll);

    if (!bOpen)
        return false;

    uint8 Params[0x7C];
    std::vector<uint64> Columns;
    int32 Version = 0;
    int64 PayloadSize = 0;
    UObject* Chunk = nullptr;

    GetParams(NavMesh, Params);

    auto bHeader = SerializeHeader(GetImageStamp(), Params, CachedAreas, CachedLinks, Columns, Version, PayloadSize);
    auto bPayload = bHeader && PayloadSize == CacheSize - int64(CacheStream.tellg()) && Version >= 20 && Version <= 26;
    auto RuntimeAreas = GetAreas(NavMesh);
    auto RuntimeLinks = GetLinks(NavSystem);
    auto bAreaNames = bPayload && HasCachedAreaNames(NavMesh);
    auto bAreaIds = bPayload && IsSubset(RuntimeAreas, CachedAreas, false);
    auto bLinks = bPayload && IsSubset(RuntimeLinks, CachedLinks, false);
    int32 Remapped = 0;

    NavDiag("HEADER ok %d payloadOk %d version %d stamp %08X cachedAreas %d cachedLinks %d columns %d runtimeAreas %d runtimeLinks %d areaNamesOk %d areaIdsOk %d linksOk %d",
        int(bHeader), int(bPayload), Version, GetImageStamp(), int(CachedAreas.size()), int(CachedLinks.size()), int(Columns.size()), int(RuntimeAreas.size()), int(RuntimeLinks.size()), int(bAreaNames), int(bAreaIds), int(bLinks));

    for (auto& [Name, AreaId] : RuntimeAreas)
    {
        auto CachedId = FindCachedAreaId(Name);

        if (CachedId != AreaId)
        {
            Remapped++;
            NavDiag("AREA %ls runtime %d cached %d", Name.c_str(), AreaId, CachedId);
        }
    }

    int32 MissingLinks = 0;

    for (auto Link : RuntimeLinks)
    {
        if (std::find(CachedLinks.begin(), CachedLinks.end(), Link) == CachedLinks.end() && MissingLinks++ < 40)
            NavDiag("LINK runtime id 0x%llX not in cache", Link);
    }

    NavDiag("LINKS runtime ids not in cache %d", MissingLinks);

    if (bPayload && bAreaNames && bLinks)
    {
        RemapAreas(NavMesh);
        Chunk = UGameplayStatics::SpawnObject(URecastNavMeshDataChunk::StaticClass(), NavMesh);
        *(FName*)(uint64(Chunk) + Member::FortniteAI::NavDataChunk_NavigationDataName) = NavMesh->Name;
        SerializeRecastData(Chunk, Archive, Version);
    }

    auto bConsumed = CacheStream && int64(CacheStream.tellg()) == CacheSize;

    CacheStream.close();

    auto Tiles = Chunk && bConsumed ? *(int32*)(uint64(Chunk) + Member::FortniteAI::RecastNavMeshDataChunk_NumTiles) : 0;

    if (!Tiles)
    {
        NavDiag("RESULT consumed %d tiles 0 attached 0", int(bConsumed));
        return false;
    }

    TArray<uint64> Refs;

    AttachTiles(Chunk, &Refs, NavMesh, false, false);

    auto bAttached = Refs.Num() == Tiles;

    NavDiag("RESULT consumed %d tiles %d refs %d attached %d remappedAreas %d", int(bConsumed), Tiles, Refs.Num(), int(bAttached), Remapped);

    if (!bAttached)
        RebuildAll(NavMesh);
    else
    {
        auto Generator = *(void**)(uint64(NavMesh) + Member::FortniteAI::NavigationData_Generator);

        ((void (*)(void*))(*(void***)Generator)[VFT::FortniteAI::NavDataGenerator_CancelBuild])(Generator);

        for (auto Column : Columns)
            MarkEmptyTileCacheLayers(NavMesh, int32(Column), int32(Column >> 32));

        ((void (*)(ARecastNavMesh*, TArray<uint64>*))static_cast<UObject*>(NavMesh)->VTable[VFT::FortniteAI::RecastNavMesh_OnTilesAttached])(NavMesh, &Refs);
    }

    Refs.Free();

    return bAttached;
}

static void BakeCache(UNavigationSystemV1* NavSystem, ARecastNavMesh* NavMesh)
{
    static auto SerializeRecastData = NativeFn<void (*)(UObject*, void*, int32)>(Native::FortniteAI::RecastNavMeshDataChunk_Serialize);

    TArray<ANavMeshBoundsVolume*> Volumes;
    FBox Bounds{};

    GetAll<ANavMeshBoundsVolume>(Volumes);

    for (auto Volume : Volumes)
    {
        if (!Volume || !(*(uint32*)&Volume->SupportedAgents & *(uint32*)&NavSystem->SupportedAgentsMask))
            continue;

        FVector Origin, Extent;
        Volume->GetActorBounds(false, &Origin, &Extent, false);

        auto Min = Origin - Extent;
        auto Max = Origin + Extent;

        if (Bounds.bIsValid)
        {
            Min = FVector((std::min)(Min.X, Bounds.Min.X), (std::min)(Min.Y, Bounds.Min.Y), (std::min)(Min.Z, Bounds.Min.Z));
            Max = FVector((std::max)(Max.X, Bounds.Max.X), (std::max)(Max.Y, Bounds.Max.Y), (std::max)(Max.Z, Bounds.Max.Z));
        }

        Bounds.Min = Min;
        Bounds.Max = Max;
        Bounds.bIsValid = true;
    }

    Volumes.Free();

    auto Path = GetCachePath();
    auto ChunkActor = Bounds.bIsValid && !Path.empty() ? SpawnActor<ANavigationDataChunkActor>(FVector{}, FRotator{}) : nullptr;

    if (!ChunkActor)
        return;

    FBox TilesBounds{};

    ((void (*)(ARecastNavMesh*, FBox*, ANavigationDataChunkActor*, FBox*))static_cast<UObject*>(NavMesh)->VTable[VFT::FortniteAI::RecastNavMesh_BuildChunk])(NavMesh, &Bounds, ChunkActor, &TilesBounds);

    auto Chunk = ChunkActor->NavDataChunks.Num() > 0 ? ChunkActor->NavDataChunks[0] : nullptr;
    auto TempPath = Path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";

    NavDiag("BAKE path %ls bounds %.0f %.0f %.0f %.0f %.0f %.0f tiles %d", Path.c_str(), Bounds.Min.X, Bounds.Min.Y, Bounds.Min.Z, Bounds.Max.X, Bounds.Max.Y, Bounds.Max.Z, Chunk ? *(int32*)(uint64(Chunk) + Member::FortniteAI::RecastNavMeshDataChunk_NumTiles) : -1);

    if (Chunk && OpenCache(TempPath, false))
    {
        uint8 Params[0x7C];
        auto Areas = GetAreas(NavMesh);
        auto Links = GetLinks(NavSystem);
        std::vector<uint64> Columns;
        int32 Version = 26;
        int64 PayloadSize = 0;

        GetParams(NavMesh, Params);

        ForEachSetElement(*(uint64*)(uint64(NavMesh) + Member::FortniteAI::RecastNavMesh_Impl) + 0x10, [&](uint8* Element)
        {
            if (!*(int32*)(Element + 0x10))
                Columns.push_back(*(uint64*)Element);
        });

        SerializeHeader(GetImageStamp(), Params, Areas, Links, Columns, Version, PayloadSize);

        auto PayloadStart = int64(CacheStream.tellp());

        SerializeRecastData(Chunk, Archive, Version);
        PayloadSize = int64(CacheStream.tellp()) - PayloadStart;
        CacheStream.seekp(PayloadStart - int64(sizeof(PayloadSize)));
        Serialize(PayloadSize);
        CacheStream.close();

        if (CacheStream.fail() || !MoveFileExW(TempPath.c_str(), Path.c_str(), MOVEFILE_REPLACE_EXISTING))
            DeleteFileW(TempPath.c_str());
    }

    ChunkActor->K2_DestroyActor();
}

static void RemoveNavigationLocks(UAthenaNavSystem* NavSystem)
{
    auto NavMesh = (ARecastNavMesh*)NavSystem->MainNavData;

    if constexpr (bNavCacheSupported)
    {
        auto bLocked = (*(uint8*)(uint64(NavSystem) + Member::FortniteAI::NavigationSystem_InitialLockFlags) & 1) != 0;
        auto bGenerator = NavMesh && *(void**)(uint64(NavMesh) + Member::FortniteAI::NavigationData_Generator);

        NavDiag("LOCKS lockBit %d navMesh %d athena %d generator %d", int(bLocked), NavMesh != nullptr, NavMesh && NavMesh->IsA(AAthenaNavMesh::StaticClass()), int(bGenerator));

        if (bLocked && bGenerator && NavMesh->IsA(AAthenaNavMesh::StaticClass()))
            bNavCacheAttached = AttachCache(NavSystem, NavMesh);
    }

    RemoveNavigationLocksOG(NavSystem);
}

void UAthenaNavSystem__Init()
{
    if constexpr (bNavCacheSupported)
    {
        static_assert(VFT::FortniteAI::Archive_GetCustomVersions < sizeof(ArchiveVTable) / sizeof(void*) && VFT::FortniteAI::Archive_Serialize < sizeof(ArchiveVTable) / sizeof(void*));

        memcpy(FortniteMainVersion, (void*)(ImageBase + Native::FortniteAI::FortniteMainVersionGuid), 0x10);
        FortniteMainVersion[4] = 170;
        CustomVersions[0] = FortniteMainVersion;
        CustomVersions[1] = (void*)0x100000001;
        ArchiveVTable[VFT::FortniteAI::Archive_GetCustomVersions] = (void*)GetCustomVersions;
        ArchiveVTable[VFT::FortniteAI::Archive_Serialize] = (void*)ArchiveSerialize;
        Archive[0] = uint64(ArchiveVTable);
        Archive[1] = uint64(&Archive[2]);

        Hook(ImageBase + Native::FortniteAI::AthenaNavSystem_RemoveNavigationLocks, RemoveNavigationLocks, RemoveNavigationLocksOG);
    }
    else
        printf("[FortniteAI] nav cache disabled, the 23.10 recast offsets are not set\n");
}

static bool bNavLocksReleased = false;
static bool bNavLocksChecked = false;
static uint64 NavLocksReleasedAt = 0;

// 23.10: on a real server AFortGameSessionDedicatedAthena releases the navigation build locks once the playlist is in (0x8968B38,
// "Removing navigation locks" -> UAthenaNavSystem::RemoveNavigationLocks). This server runs without that game session, so the locks were
// never released, the navmesh was never built and the bots could not move. Release them at the same point; if the build is still locked
// 10 s later, remove whatever lock is left so the navmesh does get built.
static void ReleaseNavigationLocks(UWorld* World)
{
    static auto RemoveNavigationLocksNative = NativeFn<void (*)(UNavigationSystemV1*)>(Native::FortniteAI::AthenaNavSystem_RemoveNavigationLocks);
    static auto RemoveNavigationBuildLock = NativeFn<void (*)(UNavigationSystemV1*, uint8, int32)>(Native::FortniteAI::NavigationSystem_RemoveNavigationBuildLock);

    if (bNavLocksChecked || !World || !World->GameState || !World->AuthorityGameMode || !World->AuthorityGameMode->IsA(AFortGameModeAthena::StaticClass()))
        return;

    auto NavSystem = (UNavigationSystemV1*)World->NavigationSystem;

    if (!NavSystem || !((AFortGameStateAthena*)World->GameState)->bPlaylistDataIsLoaded)
        return;

    auto& LockFlags = *(uint8*)(uint64(NavSystem) + Member::FortniteAI::NavigationSystem_BuildLockFlags);

    if (!bNavLocksReleased)
    {
        bNavLocksReleased = true;
        NavLocksReleasedAt = GetTickCount64();

        auto FlagsBefore = LockFlags;
        auto AthenaLock = *(uint8*)(uint64(NavSystem) + Member::FortniteAI::NavigationSystem_InitialLockFlags) & 1;

        if (RemoveNavigationLocksNative && NavSystem->IsA(UAthenaNavSystem::StaticClass()))
            RemoveNavigationLocksNative(NavSystem);

        BotDiag("[FortniteAI] navigation: released the build locks (lock flags 0x%02X -> 0x%02X, athena lock %d), nav system %s, navmesh %s", FlagsBefore, LockFlags, AthenaLock,
                NavSystem->Class->GetName().c_str(), NavSystem->MainNavData ? NavSystem->MainNavData->GetName().c_str() : "none");
        return;
    }

    if (GetTickCount64() - NavLocksReleasedAt < 10000)
        return;

    bNavLocksChecked = true;

    if (!LockFlags)
        return;

    auto FlagsBefore = LockFlags;

    if (RemoveNavigationBuildLock)
        RemoveNavigationBuildLock(NavSystem, FlagsBefore, 0);

    BotDiag("[FortniteAI] navigation: still locked 10 s after the release (lock flags 0x%02X), removed the remaining locks -> 0x%02X", FlagsBefore, LockFlags);
}

void UAthenaNavSystem__Tick()
{
    static auto OnInitialPlaylistLoad = NativeFn<void (*)(UNavigationSystemV1*)>(Native::FortniteAI::AthenaNavSystem_OnInitialPlaylistLoad);
    static UWorld* TrackedWorld = nullptr;
    static uint64 ReadyTime = 0;

    auto World = UWorld::GetWorld();

    if (World != TrackedWorld)
    {
        TrackedWorld = World;
        ReadyTime = 0;
        bNavCacheDone = bNavCacheAttached = false;
        bNavLocksReleased = bNavLocksChecked = false;
    }

    ReleaseNavigationLocks(World);

    if (bNavCacheDone)
        return;

    if (!World || !World->GameState || !World->AuthorityGameMode || !World->AuthorityGameMode->IsA(AFortGameModeAthena::StaticClass()))
        return;

    auto NavSystem = (UNavigationSystemV1*)World->NavigationSystem;
    auto bPlaylistLoaded = ((AFortGameStateAthena*)World->GameState)->bPlaylistDataIsLoaded;

    if (!NavSystem && !((AFortGameModeAthena*)World->AuthorityGameMode)->bWorldIsReady)
        return;

    if constexpr (Member::FortniteAI::AthenaNavSystem_PlaylistLoadPending != 0)
    {
        if (OnInitialPlaylistLoad && NavSystem && NavSystem->IsA(UAthenaNavSystem::StaticClass()) && *(uint64*)(uint64(NavSystem) + Member::FortniteAI::AthenaNavSystem_PlaylistLoadPending) && bPlaylistLoaded)
        {
            NavDiag("PLAYLISTUNLOCK nav system born after the initial playlist load navMesh %d", NavSystem->MainNavData != nullptr);
            OnInitialPlaylistLoad(NavSystem);
        }
    }

    auto Now = GetTickCount64();

    if (bPlaylistLoaded && !ReadyTime)
        ReadyTime = Now;

    auto bMatchStarted = World->GameState->HasMatchStarted();
    auto bTimedOut = ReadyTime && Now - ReadyTime >= 60000;

    // 23.10: the match start waits on this flag, so a navmesh that never unlocks must not hold it forever
    if (!bTimedOut && (bNavCacheAttached ? !bMatchStarted : UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World)))
        return;

    bNavCacheDone = true;

    if constexpr (bNavCacheSupported)
    {
        auto NavMesh = NavSystem ? (ARecastNavMesh*)NavSystem->MainNavData : nullptr;

        if (!NavMesh || !NavMesh->IsA(AAthenaNavMesh::StaticClass()) || !*(void**)(uint64(NavMesh) + Member::FortniteAI::NavigationData_Generator))
        {
            NavDiag("DONE without athena navmesh navSystem %d navMesh %d world %s", NavSystem != nullptr, NavMesh != nullptr, World->Name.GetRawString().c_str());
            return;
        }

        NavDiag("TICK attached %d matchStarted %d timedOut %d runtimeAreas %d runtimeLinks %d", int(bNavCacheAttached), int(bMatchStarted), int(bTimedOut), int(GetAreas(NavMesh).size()), int(GetLinks(NavSystem).size()));

        if (bNavCacheAttached && (!IsSubset(GetAreas(NavMesh), CachedAreas, true) || !IsSubset(GetLinks(NavSystem), CachedLinks, true)))
        {
            NavDiag("LATE MISMATCH rebuild and delete");
            RebuildAll(NavMesh);
            DeleteFileW(GetCachePath().c_str());
            bNavCacheAttached = false;
        }
        else if (!bNavCacheAttached && !bMatchStarted && !UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World))
        {
            NavDiag("BAKE start");
            BakeCache(NavSystem, NavMesh);
            NavDiag("BAKE done");
        }
    }
}
