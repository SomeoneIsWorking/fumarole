#pragma once

#include "config/config.h"
#include "content/install_store.h"
#include "launch/launch_option.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// Everything needed to start a macOS game with fumarole's steamclient: run `program` (fumarole's
// own `steam-host`) with `arguments` in `working_dir`, with `environment` set over the caller's.
struct NativeCommand {
    std::uint32_t app_id = 0;
    std::filesystem::path program;
    std::vector<std::string> arguments;
    std::vector<std::pair<std::string, std::string>> environment;
    std::filesystem::path working_dir;
    std::filesystem::path executable;
    std::filesystem::path log;
};

struct NativeLaunchRequest {
    // The steamclient's log; default `<data>/logs/<appid>.log`.
    std::optional<std::filesystem::path> log;
    // Appended after the launch option's arguments.
    std::vector<std::string> extra_arguments;
};

// Builds the command that runs a macOS install's launch option under `fumarole steam-host`, which
// stands in for the Steam process the game's libsteam_api looks for.
class NativeLauncher {
  public:
    explicit NativeLauncher(const Config& config);

    NativeCommand prepare(const content::InstallRecord& record, const LaunchOption& option,
                          const NativeLaunchRequest& request) const;

    // Runs the command and waits for it; returns its exit status (128 + signal if killed). A stop
    // signal meanwhile is passed on, and steam-host passes it to the game.
    static int run(const NativeCommand& command);

  private:
    std::filesystem::path config_dir_;
    std::filesystem::path data_dir_;
    std::filesystem::path macos_binaries_dir_;
};

// `fumarole steam-host --steam-dir <dir> -- <game> [arguments]`: answers the Steam path query on
// `com.valvesoftware.steam.ipctool` with `<dir>` (where steamclient.dylib is), runs the game as a
// child in its own process group, and returns its exit status. Refuses while Steam is running,
// since the name is then Steam's and the game would sign in through it.
int run_steam_host(const std::filesystem::path& steam_dir, const std::vector<std::string>& game);

// The binary a launch option's executable names: itself, or a bundle's CFBundleExecutable.
std::filesystem::path bundle_executable(const std::filesystem::path& path);

} // namespace fumarole::launch
