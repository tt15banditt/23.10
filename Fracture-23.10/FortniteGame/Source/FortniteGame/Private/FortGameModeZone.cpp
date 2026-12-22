#include "pch.h"
#include "Shared.h"
#include "FortniteGame/Source/FortniteGame/Public/FortGameModeZone.h"

INIT_MODULE(AFortGameModeZone);
INIT_TICKER(AFortGameModeZone);

// The MCP voice token request needs every native and interface vtable index below; until they are set for 23.10 the token reply is "disabled".
inline constexpr bool bVoiceChatHttp =
    Native::Engine::IOnlineSubsystem_Get && Native::Engine::GetMcpGameService && Native::Engine::GetIdentityInterface && Native::Engine::McpProcessRequest &&
    Native::Engine::TSharedRef_Destructor && Native::Engine::McpSubsystemName && Native::Engine::TJsonReaderFactory_Create && Native::Engine::FJsonSerializer_Deserialize &&
    Native::Engine::TryGetStringField && VFT::Engine::IdentityInterface_GetUniquePlayerId && VFT::Engine::McpGameService_CreateRequest && VFT::Engine::McpGameService_GetBaseUrl &&
    VFT::Engine::HttpRequest_GetStatus && VFT::Engine::HttpRequest_SetVerb && VFT::Engine::HttpRequest_SetURL && VFT::Engine::HttpRequest_SetContentAsString &&
    VFT::Engine::HttpRequest_SetHeader && VFT::Engine::HttpRequest_GetResponse && VFT::Engine::HttpResponse_GetContentAsString;

struct FVoiceChatTokenRequest
{
    TWeakObjectPtr<AFortPlayerControllerZone> PlayerController;
    int32 RequestID;
    FString ChannelName;
    FSharedRef HttpRequest;
};

static std::vector<FVoiceChatTokenRequest> VoiceChatTokenRequests;
static std::wstring CurrentGameSessionId;

static const std::wstring& GetCurrentGameSessionId()
{
    if (CurrentGameSessionId.empty())
    {
        std::random_device Device;
        CurrentGameSessionId = std::format(L"{:08x}{:08x}{:08x}{:08x}", Device(), Device(), Device(), Device());
    }

    return CurrentGameSessionId;
}

static FString UniqueIdToString(const FUniqueNetIdRepl& UniqueId)
{
    static auto ToString = NativeFn<FString* (*)(const FUniqueNetIdRepl*, FString*)>(Native::Engine::UniqueNetIdRepl_ToString);

    FString Id;

    if (ToString)
    {
        ToString(&UniqueId, &Id);
        return Id;
    }

    // The debug string is "<Type>:<Id>".
    Id = UFortKismetLibrary::GetDebugStringForUniqueId(UniqueId);
    auto Text = Id.Num() > 1 ? Id.ToWString() : L"";
    Id.Free();

    if (auto Colon = Text.find_last_of(L':'); Colon != std::wstring::npos)
        Text = Text.substr(Colon + 1);

    return Text.empty() ? FString() : FString(Text.c_str());
}

static std::wstring GenerateVoiceChatChannel(AFortGameModeAthena* GameMode, AFortPlayerControllerZone* PlayerController)
{
    static auto EvaluateVoiceChannelMutators = NativeFn<bool (*)(AFortGameModeAthena*, FString*, AFortPlayerControllerZone*)>(Native::Engine::EvaluateVoiceChannelMutators);

    auto GameState = (AFortGameStateAthena*)GameMode->GameState;
    auto PlayerState = (AFortPlayerStateAthena*)PlayerController->PlayerState;

    if (!GameState || !GameState->IsA(AFortGameStateAthena::StaticClass()) || !PlayerState || !PlayerState->IsA(AFortPlayerStateAthena::StaticClass()))
        return L"";

    auto& GameSessionId = GetCurrentGameSessionId();
    FString MutatorChannel;
    auto bMutatorChannel = EvaluateVoiceChannelMutators && ReadGlobal<int32>(Native::Engine::EnableVoiceChannelMutatorUsage, 0) && EvaluateVoiceChannelMutators(GameMode, &MutatorChannel, PlayerController);
    auto MutatorChannelName = MutatorChannel.Num() > 1 ? MutatorChannel.ToWString() : L"";

    MutatorChannel.Free();

    if (bMutatorChannel)
        return MutatorChannelName.empty() ? L"" : GameSessionId + L"." + MutatorChannelName;

    // 23.10: no bForceDisableTeamOrSquadGameChannel on the playlist and no WholeServer channel.
    auto Playlist = GameState->CurrentPlaylistInfo.BasePlaylist;

    if (PlayerState->bOnlySpectator)
        return L"";

    auto CustomGameChannel = Playlist && Playlist->ShouldUseCustomGameChannel.Evaluate(0.f) > 0.f ? Playlist->CustomGameChannel : ECustomGameVoiceChannel::Squad;

    if (CustomGameChannel == ECustomGameVoiceChannel::FullTeam)
        return GameSessionId + L"." + std::to_wstring(PlayerState->TeamIndex);

    int32 NumberOfPlayersInSquad = 0;

    for (auto& Member : GameState->GameMemberInfoArray.Members)
    {
        if (Member.SquadId == PlayerState->SquadId)
            NumberOfPlayersInSquad++;
    }

    return NumberOfPlayersInSquad > 1 ? GameSessionId + L"." + std::to_wstring(PlayerState->SquadId) : L"";
}

void SendVoiceChatChannelJoin(AFortGameModeZone* GameMode, AFortPlayerControllerZone* PlayerController)
{
    static auto VoiceChatChannelName = FName(L"VoiceChatChannel");

    if (!PlayerController)
        return;

    auto Channel = GenerateVoiceChatChannel((AFortGameModeAthena*)GameMode, PlayerController);

    if (Channel == PlayerController->VoiceChatChannel.ToWString())
        return;

    PlayerController->VoiceChatChannel.Free();
    PlayerController->VoiceChatChannel = Channel.empty() ? FString() : FString(Channel.c_str());
    UNetPushModelHelpers::MarkPropertyDirty(PlayerController, VoiceChatChannelName);
}

static void SendVoiceChatToken(AFortGameModeZone*, AFortPlayerControllerZone* PlayerController, int32 RequestID, bool, const FString& ChannelName)
{
    if (!PlayerController)
        return;

    if constexpr (bVoiceChatHttp)
    {
        static auto IOnlineSubsystem_Get = NativeFn<void* (*)(const FName&)>(Native::Engine::IOnlineSubsystem_Get);
        static auto GetMcpGameService = NativeFn<FSharedRef* (*)(void*, FSharedRef*)>(Native::Engine::GetMcpGameService);
        static auto GetIdentityInterface = NativeFn<FSharedRef* (*)(void*, FSharedRef*)>(Native::Engine::GetIdentityInterface);
        static auto ProcessRequest = NativeFn<void (*)(void*, void*, const void*, const FSharedRef*)>(Native::Engine::McpProcessRequest);
        static auto TSharedRef_Destructor = NativeFn<void (*)(FSharedRef*)>(Native::Engine::TSharedRef_Destructor);
        static auto McpSubsystemName = GlobalPtr<FName>(Native::Engine::McpSubsystemName);

        auto PlayerState = PlayerController->PlayerState;
        auto& VoiceChatChannel = PlayerController->VoiceChatChannel;
        auto Subsystem = PlayerState && VoiceChatChannel.Num() > 1 ? IOnlineSubsystem_Get(*McpSubsystemName) : nullptr;
        FSharedRef GameService{};
        FSharedRef Identity{};
        FSharedRef UserId{};

        if (Subsystem)
        {
            GetMcpGameService(Subsystem, &GameService);
            GetIdentityInterface(Subsystem, &Identity);
        }

        if (Identity.Object)
        {
            auto GetUniquePlayerId = (FSharedRef* (*)(void*, FSharedRef*, int32))(*(void***)Identity.Object)[VFT::Engine::IdentityInterface_GetUniquePlayerId];

            GetUniquePlayerId(Identity.Object, &UserId, 0);
        }

        if (GameService.Object && UserId.Object)
        {
            auto CreateRequest = (FSharedRef* (*)(void*, FSharedRef*))(*(void***)GameService.Object)[VFT::Engine::McpGameService_CreateRequest];
            auto GetBaseUrl = (FString* (*)(void*, FString*))(*(void***)GameService.Object)[VFT::Engine::McpGameService_GetBaseUrl];
            FSharedRef HttpRequest{};
            FString BaseUrl;

            CreateRequest(GameService.Object, &HttpRequest);
            GetBaseUrl(GameService.Object, &BaseUrl);

            auto AccountId = UniqueIdToString(PlayerState->UniqueId);
            auto HttpRequestVTable = *(void***)HttpRequest.Object;
            auto SetVerb = (void (*)(void*, const FString&))HttpRequestVTable[VFT::Engine::HttpRequest_SetVerb];
            auto SetURL = (void (*)(void*, const FString&))HttpRequestVTable[VFT::Engine::HttpRequest_SetURL];
            auto SetContentAsString = (void (*)(void*, const FString&))HttpRequestVTable[VFT::Engine::HttpRequest_SetContentAsString];
            auto SetHeader = (void (*)(void*, const FString&, const FString&))HttpRequestVTable[VFT::Engine::HttpRequest_SetHeader];
            auto URL = FString((BaseUrl.ToWString() + L"/api/game/v2/voice/" + AccountId.ToWString() + L"/dedicated_server/createJoinToken").c_str());
            auto Content = FString((L"{\"channelName\":\"" + VoiceChatChannel.ToWString() + L"\"}").c_str());
            auto HeaderName = FString(L"Content-Type");
            auto HeaderValue = FString(L"application/json");
            auto Verb = FString(L"POST");

            SetURL(HttpRequest.Object, URL);
            SetContentAsString(HttpRequest.Object, Content);
            SetHeader(HttpRequest.Object, HeaderName, HeaderValue);
            SetVerb(HttpRequest.Object, Verb);
            ProcessRequest(Subsystem, GameService.Object, UserId.Object, &HttpRequest);

            VoiceChatTokenRequests.push_back({ PlayerController, RequestID, FString(VoiceChatChannel.CStr()), HttpRequest });

            Verb.Free();
            HeaderValue.Free();
            HeaderName.Free();
            Content.Free();
            URL.Free();
            AccountId.Free();
            BaseUrl.Free();

            TSharedRef_Destructor(&UserId);
            TSharedRef_Destructor(&Identity);
            TSharedRef_Destructor(&GameService);
            return;
        }

        TSharedRef_Destructor(&UserId);
        TSharedRef_Destructor(&Identity);
        TSharedRef_Destructor(&GameService);
    }

    auto Error = FString(L"disabled");

    PlayerController->ClientVoiceChatSendJoinToken(RequestID, false, Error, FString(), ChannelName);
    Error.Free();
}

static void OnHttpRequestJoinTokenComplete(FVoiceChatTokenRequest& Request, bool bSucceeded)
{
    if constexpr (bVoiceChatHttp)
    {
        static auto TJsonReaderFactory_Create = NativeFn<FSharedRef* (*)(FSharedRef*, const FString*)>(Native::Engine::TJsonReaderFactory_Create);
        static auto FJsonSerializer_Deserialize = NativeFn<bool (*)(void*, FSharedRef*, int32)>(Native::Engine::FJsonSerializer_Deserialize);
        static auto TryGetStringField = NativeFn<bool (*)(void*, const FJsonKey*, FString*)>(Native::Engine::TryGetStringField);
        static auto TSharedRef_Destructor = NativeFn<void (*)(FSharedRef*)>(Native::Engine::TSharedRef_Destructor);
        alignas(16) static const FJsonKey TokenField{ L"token", 5 };
        alignas(16) static const FJsonKey ErrorCodeField{ L"errorCode", 9 };

        FString Token;
        FString Error;
        FSharedRef Response{};

        if (bSucceeded)
        {
            auto GetResponse = (FSharedRef* (*)(void*, FSharedRef*))(*(void***)Request.HttpRequest.Object)[VFT::Engine::HttpRequest_GetResponse];

            GetResponse(Request.HttpRequest.Object, &Response);
        }

        if (Response.Object)
        {
            auto GetContentAsString = (FString* (*)(void*, FString*))(*(void***)Response.Object)[VFT::Engine::HttpResponse_GetContentAsString];
            FString Content;
            FSharedRef JsonReader{};
            FSharedRef JsonObject{};

            GetContentAsString(Response.Object, &Content);
            TJsonReaderFactory_Create(&JsonReader, &Content);

            if (FJsonSerializer_Deserialize(JsonReader.Object, &JsonObject, 0) && JsonObject.Object && !TryGetStringField(JsonObject.Object, &TokenField, &Token))
                TryGetStringField(JsonObject.Object, &ErrorCodeField, &Error);

            TSharedRef_Destructor(&JsonObject);
            TSharedRef_Destructor(&JsonReader);
            Content.Free();
        }

        auto bSuccess = Token.Num() > 1;

        if (!bSuccess && Error.Num() <= 1)
        {
            Error.Free();
            Error = FString(L"disabled");
        }

        if (auto PlayerController = Request.PlayerController.Get())
            PlayerController->ClientVoiceChatSendJoinToken(Request.RequestID, bSuccess, Error, Token, Request.ChannelName);

        Token.Free();
        Error.Free();
        Request.ChannelName.Free();
        TSharedRef_Destructor(&Response);
        TSharedRef_Destructor(&Request.HttpRequest);
    }
}

void AFortGameModeZone__Init()
{
    Hook(ImageBase + Native::Engine::SendVoiceChatToken, SendVoiceChatToken);
    HookEvery<AFortGameModeZone>(VFT::Engine::GameModeZone_SendVoiceChatChannelJoin, SendVoiceChatChannelJoin);
}

void AFortGameModeZone__Tick()
{
    if constexpr (bVoiceChatHttp)
    {
        for (auto It = VoiceChatTokenRequests.begin(); It != VoiceChatTokenRequests.end();)
        {
            auto GetStatus = (EHttpRequestStatus (*)(void*))(*(void***)It->HttpRequest.Object)[VFT::Engine::HttpRequest_GetStatus];
            auto Status = GetStatus(It->HttpRequest.Object);

            if (Status == EHttpRequestStatus::NotStarted || Status == EHttpRequestStatus::Processing)
            {
                It++;
                continue;
            }

            OnHttpRequestJoinTokenComplete(*It, Status == EHttpRequestStatus::Succeeded);
            It = VoiceChatTokenRequests.erase(It);
        }
    }
}
