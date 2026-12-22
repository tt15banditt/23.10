#pragma once

/*
* Fracture 23.10 configuration. Same globals as Remix 32.11, plus the bot fill settings.
* Everything here is read at runtime, so change a value and rebuild.
*/

// ---------------------------------------------------------------- Playlist / match
inline bool bReload = false; // 23.10 has no Reload playlist, kept for parity with 32.11
inline std::wstring ReloadPlaylist = L"/Game/Athena/Playlists/Playlist_DefaultSolo.Playlist_DefaultSolo";
inline std::wstring Playlist = bReload ? ReloadPlaylist : L"/Game/Athena/Playlists/Playlist_DefaultSolo.Playlist_DefaultSolo";
inline int Port = 7777;

// ---------------------------------------------------------------- AI / player bots
inline bool bEnableAis = true;          // master switch for the Phoebe player bots
inline bool& bPlayerBots = bEnableAis;  // 32.11 name, same switch
inline int MaxPlayerBots = 96;          // bots to fill the match with (capped at playlist MaxPlayers - humans)
inline bool bBotsWaitForNavmesh = false;// true = bots wait for the navmesh before spawning (slower, but they move better)
inline bool bEnableBosses = true;       // NPC bosses / henchmen from the playlist AI services
inline bool bEnableWildlife = true;     // wildlife spawners

// ---------------------------------------------------------------- Zones / respawn
inline bool bEnableZones = true;
inline bool bForceRespawns = false;
inline bool bStormRespawns = false;

// ---------------------------------------------------------------- Late game
inline bool bLateGame = false;
inline int LateGameZone = 3;
inline bool bLateGameLongZone = true;
inline bool bLateGameMovingBus = true;
inline std::vector<std::pair<std::wstring, int>> LateGameLoadout;

// ---------------------------------------------------------------- Networking (23.10 replication loop in NetDriver.cpp)
inline int MinClientNetSpeed = 1000000;     // bytes/s floor for each player's send budget. The engine default (10-15 KB/s) would take minutes to send a full match
inline int MaxNewChannelsPerFrame = 150;    // actor channels opened per player per frame, spreads the initial burst over a few frames
inline bool bLogReplication = true;         // one status line every 10 s while players are connected (actors considered / channels open)

// ---------------------------------------------------------------- Backend / replays
inline bool bRecordReplays = false;
inline std::wstring BackendUrl;
inline std::wstring ClientId;
inline std::wstring ClientSecret;

// ---------------------------------------------------------------- Runtime state (do not edit)
inline bool bInit = false;
inline bool bReady = false;
