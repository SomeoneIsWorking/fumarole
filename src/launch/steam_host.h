#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// `fumarole steam-host`: the stand-in for the Steam process a native game's libsteam_api looks
// for, which runs the game as its child. One implementation per host OS (steam_host_macos.cpp,
// steam_host_linux.cpp).

// What `launch` passes steam-host and the game for one app: steam-host's options before `--` and
// the variables the game needs beyond fumarole's own.
struct SteamHostSetup {
    std::vector<std::string> options;
    std::vector<std::pair<std::string, std::string>> environment;
};

// Throws when fumarole's native steamclient is not in `binaries_dir`.
SteamHostSetup steam_host_setup(const std::filesystem::path& binaries_dir,
                                const std::filesystem::path& data_dir, std::uint32_t app_id);

struct SteamHostRequest {
    // fumarole's native steamclient directory (`--steam-dir`).
    std::filesystem::path steam_dir;
    // Linux: the game's private home (`--home`), whose `.steam` is fumarole's, and the user's
    // own home it mirrors.
    std::filesystem::path home;
    std::filesystem::path user_home;
    // The game's executable and arguments.
    std::vector<std::string> game;
};

// Parses `--steam-dir DIR [--home DIR] -- GAME [arguments]`; false when malformed.
bool parse_steam_host(const std::vector<std::string>& words, SteamHostRequest& request);

// Answers the game's libsteam_api as Steam would, runs the game as a child in its own process
// group (stop signals passed on, SIGKILL 5 s later) and returns its exit status. Refuses while
// another Steam (Valve's, or another launch of the same app) would answer instead.
int run_steam_host(const SteamHostRequest& request);

// The program a launch option names: itself, or on macOS a bundle's CFBundleExecutable.
std::filesystem::path game_executable(const std::filesystem::path& named);

} // namespace fumarole::launch
