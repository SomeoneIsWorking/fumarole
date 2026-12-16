// friends_probe.exe <out.txt> <steam_api.dll> <accessor> [seconds]: a game's view of the friends
// list. Loads a game's own steam_api (whose flat API is the seam), initialises it, runs callbacks
// for a while so names arrive, then writes the friend count and each friend's relationship,
// persona state, game and name to <out.txt> (the launcher gives the game no console).
// <accessor> is the dll's ISteamFriends export, e.g. SteamAPI_SteamFriends_v017. Run it where the
// game would run, under fumarole-launch.exe (tools/fumarole_tools/friends_probe.py).
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace fumarole::probe {

namespace {

constexpr int kImmediateFriends = 0x4;

struct FriendGameInfo {
    std::uint64_t game_id;
    std::uint32_t game_ip;
    std::uint16_t game_port;
    std::uint16_t query_port;
    std::uint64_t lobby;
};

struct FlatApi {
    bool(__cdecl* init)() = nullptr;
    void(__cdecl* run_callbacks)() = nullptr;
    void(__cdecl* shutdown)() = nullptr;
    void*(__cdecl* friends)() = nullptr;
    int(__cdecl* friend_count)(void*, int) = nullptr;
    std::uint64_t(__cdecl* friend_by_index)(void*, int, int) = nullptr;
    const char*(__cdecl* persona_name)(void*, std::uint64_t) = nullptr;
    int(__cdecl* persona_state)(void*, std::uint64_t) = nullptr;
    int(__cdecl* relationship)(void*, std::uint64_t) = nullptr;
    bool(__cdecl* has_friend)(void*, std::uint64_t, int) = nullptr;
    bool(__cdecl* game_played)(void*, std::uint64_t, FriendGameInfo*) = nullptr;
};

template <class F> bool bind(std::FILE* out, HMODULE dll, const char* name, F& function) {
    function = reinterpret_cast<F>(GetProcAddress(dll, name));
    if (function == nullptr) {
        std::fprintf(out, "missing export %s\n", name);
    }
    return function != nullptr;
}

bool load(std::FILE* out, const char* path, const char* accessor, FlatApi& api) {
    HMODULE dll = LoadLibraryA(path);
    if (dll == nullptr) {
        std::fprintf(out, "cannot load %s (error %lu)\n", path, GetLastError());
        return false;
    }
    return bind(out, dll, "SteamAPI_Init", api.init) &&
           bind(out, dll, "SteamAPI_RunCallbacks", api.run_callbacks) &&
           bind(out, dll, "SteamAPI_Shutdown", api.shutdown) &&
           bind(out, dll, accessor, api.friends) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendCount", api.friend_count) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendByIndex", api.friend_by_index) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendPersonaName", api.persona_name) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendPersonaState", api.persona_state) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendRelationship", api.relationship) &&
           bind(out, dll, "SteamAPI_ISteamFriends_HasFriend", api.has_friend) &&
           bind(out, dll, "SteamAPI_ISteamFriends_GetFriendGamePlayed", api.game_played);
}

int report(std::FILE* out, int argc, char** argv) {
    FlatApi api;
    if (!load(out, argv[2], argv[3], api)) {
        return 1;
    }
    if (!api.init()) {
        std::fprintf(out, "SteamAPI_Init failed\n");
        return 1;
    }
    void* friends = api.friends();
    const int seconds = argc > 4 ? static_cast<int>(std::strtol(argv[4], nullptr, 10)) : 10;
    for (int tick = 0; tick < seconds * 10; ++tick) {
        api.run_callbacks();
        Sleep(100);
    }
    const int count = api.friend_count(friends, kImmediateFriends);
    std::fprintf(out, "friends: %d\n", count);
    for (int index = 0; index < count; ++index) {
        const std::uint64_t user = api.friend_by_index(friends, index, kImmediateFriends);
        FriendGameInfo game{};
        const bool playing = api.game_played(friends, user, &game);
        std::fprintf(out, "%d %llu relationship %d has %d state %d game %llu name %s\n", index,
                     static_cast<unsigned long long>(user), api.relationship(friends, user),
                     api.has_friend(friends, user, kImmediateFriends) ? 1 : 0,
                     api.persona_state(friends, user),
                     static_cast<unsigned long long>(playing ? game.game_id : 0),
                     api.persona_name(friends, user));
    }
    api.shutdown();
    return 0;
}

int run(int argc, char** argv) {
    if (argc < 4) {
        std::printf("usage: friends_probe.exe <out.txt> <steam_api.dll> <accessor> [seconds]\n");
        return 2;
    }
    std::FILE* out = nullptr;
    if (fopen_s(&out, argv[1], "w") != 0 || out == nullptr) {
        return 1;
    }
    const int status = report(out, argc, argv);
    std::fclose(out);
    return status;
}

} // namespace

} // namespace fumarole::probe

int main(int argc, char** argv) {
    return fumarole::probe::run(argc, argv);
}
