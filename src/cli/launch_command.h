#pragma once

#include "cli/app_cloud.h"
#include "config/config.h"
#include "launch/wine_launch.h"

#include <cstdint>
#include <optional>
#include <string>

// `launch`: a game started with fumarole's steamclient, its cloud synced around it.
namespace fumarole::cli {

struct LaunchArguments {
    std::uint32_t app_id = 0;
    // The build to launch; empty is the preferred build.
    std::string os;
    // The key of the launch option the player picked; empty is the one Steam starts unasked.
    std::string option;
    launch::WineLaunchRequest request;
    CloudRequest cloud;
    bool json = false;
    // JSON lines on stdout while Steam makes the game's program.
    bool progress = false;
    // The player agrees to that: Valve's client files fetched, and Steam's look at the prefix.
    bool make_program = false;
};

// Exit status when the player has to agree first (`--make-program`): sysexits' "configuration",
// which a launched game's own status is unlikely to be.
inline constexpr int kNeedsConsentStatus = 78;

// `<appid> [--os OS] [--option KEY] [--wine WINE] [--wrapper PROGRAM] [--desktop SPEC]
// [--log FILE] [--json] [--progress] [--make-program] [--no-cloud-upload] [--keep local|cloud] [--
// game arguments]`.
std::optional<LaunchArguments> parse_launch(int argc, char** argv);

// Signs in, signals the launch and syncs the cloud, then runs the game (a Windows install under
// Wine, a macOS install natively under steam-host) and syncs again after it exits. With `--json` it
// prints the command instead of running it; the caller runs
// `fumarole cloud <appid> --exited` after the game exits.
int launch_app(const Config& config, const LaunchArguments& arguments);

} // namespace fumarole::cli
