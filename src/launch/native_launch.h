#pragma once

#include "config/config.h"
#include "content/install_store.h"
#include "launch/launch_option.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::launch {

// Everything needed to start a game's own build for this OS (macOS, Linux) with fumarole's
// steamclient: run `program` (fumarole's own `steam-host`) with `arguments` in `working_dir`, with
// `environment` set over the caller's.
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

// The OS whose builds run natively here: "macos" or "linux"; empty where Windows
// builds are all that runs (Windows, Android).
std::string native_os();

// Whether `launch` runs an install of `os` here: Windows builds under Wine, and this OS's own.
bool launches_here(std::string_view os);

// Builds the command that runs a native install's launch option under `fumarole steam-host`
// (launch/steam_host.h), which stands in for the Steam process the game's libsteam_api looks for.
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
    std::filesystem::path native_binaries_dir_;
};

} // namespace fumarole::launch
