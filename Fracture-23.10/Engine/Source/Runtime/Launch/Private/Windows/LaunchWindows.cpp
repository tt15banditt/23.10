#include "pch.h"
#include "Shared.h"
#include "Config.h"
#include "Engine/Source/Runtime/Engine/Public/NetDriver.h"
#pragma comment(lib, "minhook.lib")

void Main()
{
    AllocConsole();
    FILE* Stream;
    freopen_s(&Stream, "CONOUT$", "w", stdout);
    freopen_s(&Stream, "CONOUT$", "w+", stderr);
    freopen_s(&Stream, "CONIN$", "r", stdin);

    static auto GetGameCommandLine = NativeFn<wchar_t* (*)()>(Native::Engine::GetGameCommandLine);
    static auto Strncat = NativeFn<wchar_t* (*)(wchar_t*, const wchar_t*, int32)>(Native::Engine::Strncat);

    if (GetGameCommandLine && Strncat)
        Strncat(GetGameCommandLine(), L" -RequiredPlayers=0", 0x4000);
    else
        printf("[Fracture] GetGameCommandLine/Strncat not set for 23.10, -RequiredPlayers=0 not appended\n");

    Sleep(5000);

    for (auto Command : { L"log LogFortUIDirector None", L"log LogFortUIManager None", L"net.AllowEncryption 0" })
        UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), Command, nullptr);

    WriteGlobal<int32_t>(Native::Engine::LaunchGlobalInt32, 2);
    WriteGlobal<bool>(Native::Engine::LaunchGlobalBool, false);
    WriteGlobal<uint32_t>(Native::Engine::LaunchGlobalUInt32, 1);

    // 23.10 has no Iris, so the 32.11 UObjectReplicationBridgeConfig FortInventory filter edit is gone.

    SetConsoleTitleA("Fracture 23.10 | Setting up");

    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch1, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch2, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch3, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch4, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch5, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::RetPatch6, 0xC3);

    Patch<uint32_t>(ImageBase + Native::Engine::ReturnOnePatch1, 0xC0FFC031);
    Patch<uint8_t>(ImageBase + Native::Engine::ReturnOnePatch1 + 4, 0xC3);
    Patch<uint32_t>(ImageBase + Native::Engine::ReturnOnePatch2, 0xC0FFC031);
    Patch<uint8_t>(ImageBase + Native::Engine::ReturnOnePatch2 + 4, 0xC3);
    Patch<uint32_t>(ImageBase + Native::Engine::ReturnOnePatch3, 0xC0FFC031);
    Patch<uint8_t>(ImageBase + Native::Engine::ReturnOnePatch3 + 4, 0xC3);
    Patch<uint8_t>(ImageBase + Native::Engine::JccPatch85, 0x85);
    Patch<uint8_t>(ImageBase + Native::Engine::JmpPatchEB, 0xEB);
    Patch<uint16_t>(ImageBase + Native::Engine::MovAlOnePatch, 0x01B0);
    Patch<uint32_t>(ImageBase + Native::Engine::MovAlOnePatch + 2, 0x90909090);

    // 23.10 client exe: let SpawnActor create server-only actors (AthenaAIDirector, AthenaNavMesh, ...)
    if constexpr (Native::Engine::SpawnActorClientContextJe != 0)
    {
        auto Je = (uint8_t*)(ImageBase + Native::Engine::SpawnActorClientContextJe);

        if (Je[0] == 0x0F && Je[1] == 0x84)
        {
            Patch<uint32_t>(uint64_t(Je), 0x90909090);
            Patch<uint16_t>(uint64_t(Je) + 4, 0x9090);
            printf("[Fracture] SpawnActor client/server context check disabled\n");
        }
        else
            printf("[Fracture] SpawnActor context patch skipped, unexpected bytes %02X %02X\n", Je[0], Je[1]);
    }

    MH_Initialize();

    for (auto& Initter : Initters)
        Initter();

    MH_EnableHook(MH_ALL_HOOKS);

    WriteGlobal<bool>(Native::Engine::PostInitGlobalBoolFalse, false);
    WriteGlobal<bool>(Native::Engine::PostInitGlobalBoolTrue, true);

    srand((uint32_t)time(0));

    UWorld::GetWorld()->OwningGameInstance->LocalPlayers.Remove(0);

    auto PlaylistAsset = FindObject<UFortPlaylistAthena>(Playlist.c_str());
    auto PersistentLevel = PlaylistAsset ? PlaylistAsset->PreloadPersistentLevel.ObjectID.AssetPath.PackageName : FName();
    std::wstring Open = L"open Asteria_Terrain"; // 23.10 (Chapter 4) BR map; 32.11: Apollo_Terrain_Retro

    if (!PersistentLevel.IsNone())
    {
        auto Level = PersistentLevel.GetRawString();
        Open = L"open " + std::wstring(Level.begin(), Level.end());
    }

    // Without the native listen offsets the engine creates the GameNetDriver itself on map load.
    if (Fracture_UsesEngineListen())
    {
        Open += L"?listen";

        if (Port != 7777)
            WriteGlobal<int32_t>(Native::Engine::UrlDefaultPort, Port);
    }

    printf("[Fracture] %ls\n", Open.c_str());
    UKismetSystemLibrary::ExecuteConsoleCommand(UWorld::GetWorld(), Open.c_str(), nullptr);

    Patch<uint8_t>(ImageBase + Native::Engine::PostOpenPatch84, 0x84);

    for (auto& PostLoader : PostLoaders)
        PostLoader();

    MH_EnableHook(MH_ALL_HOOKS);

    bInit = true;
}

BOOL APIENTRY DllMain(HMODULE Module, DWORD Reason, LPVOID Reserved)
{
    if (Reason == DLL_PROCESS_ATTACH)
        std::thread(Main).detach();

    return TRUE;
}
