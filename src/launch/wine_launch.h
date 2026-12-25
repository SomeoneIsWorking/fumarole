#pragma once

#include "config/config.h"
#include "content/install_store.h"
#include "content/redistributables.h"
#include "launch/launch_option.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// Everything needed to start a Windows game under Wine with fumarole's steamclient: run `wine`
// with `arguments` in `working_dir`, with `environment` set over the caller's own.
struct WineCommand {
    std::uint32_t app_id = 0;
    std::filesystem::path wine;
    // What runs `arguments` in place of `wine`, if anything (`WineLaunchRequest::wrapper`).
    std::optional<std::filesystem::path> wrapper;
    std::vector<std::string> arguments;
    std::vector<std::pair<std::string, std::string>> environment;
    std::filesystem::path working_dir;
    std::filesystem::path prefix;
    std::filesystem::path executable;
    std::filesystem::path log;
    // This launch's name in the prefix (FUMAROLE_LAUNCH_TOKEN), and the arguments that, run by
    // `wine` with `environment`, end its game and nothing else.
    std::string token;
    std::vector<std::string> stop_arguments;
};

struct WineLaunchRequest {
    // A path, or a name looked up on PATH; default `wine`.
    std::optional<std::filesystem::path> wine;
    // A program given Wine's arguments in its place: umu-run, which starts a Proton build's own
    // launcher (DXVK, VKD3D-Proton, its fixes). `wine` still names the build's Wine.
    std::optional<std::filesystem::path> wrapper;
    // The Wine virtual desktop the game runs in (launch/wine_desktop.h); none: Wine's own windows.
    std::optional<std::string> desktop;
    // The steamclient's log; default `<data>/logs/<appid>.log`.
    std::optional<std::filesystem::path> log;
    // Appended after the launch option's arguments.
    std::vector<std::string> extra_arguments;
    // Whether the account owns the app, which the launcher needs to answer the game's start check.
    bool owned = false;
    // Set for a SteamStub strong-mode game: the host directory holding Valve's genuine signed
    // steamclient (appid 1007). The launcher then runs in shell mode — ActiveProcess points at the
    // genuine steamclient and fumarole's is injected into the game (steamstub_shell.h,
    // docs/plans/steamstub-signed-shell.md).
    std::optional<std::filesystem::path> genuine_steamclient_dir;
};

// Prepares the shared Wine prefix (`<data>/prefix`, populated by Wine on first start)
// with fumarole's Windows binaries in `C:\fumarole`, and builds the command that runs the launch
// option's executable through fumarole-launch.
class WineLauncher {
  public:
    explicit WineLauncher(const Config& config);

    // `redistributables`' install scripts run inside Wine before the game (fumarole-launch).
    WineCommand prepare(const content::InstallRecord& record, const LaunchOption& option,
                        const WineLaunchRequest& request,
                        const content::Redistributables& redistributables) const;

    // The command that brings the shared prefix's Wine session up and holds it (`fumarole prefix
    // start`): the prefix readied as for a launch, then `fumarole-launch.exe --hold-prefix`.
    WineCommand prefix_session(const WineLaunchRequest& request) const;
    // Wine, wrapper, prefix and the environment every command in the prefix runs with; no files
    // change.
    WineCommand prefix_command(const WineLaunchRequest& request) const;
    // The same with the prefix readied as for a launch, for a program that runs before the game.
    WineCommand ready(const WineLaunchRequest& request) const;

    // Runs the command and waits for Wine to exit; returns its exit status (128 + signal if
    // killed). A SIGTERM, SIGINT or SIGHUP meanwhile ends this launch's game only (its launcher's
    // `--stop`), then returns 128 + that signal. Other games in the prefix keep running.
    static int run(const WineCommand& command);

  private:
    // Stages fumarole's binaries, owns the system files when install scripts will replace them,
    // and updates the prefix for a new Wine build.
    void ready_prefix(const WineCommand& command, bool owns_system_files) const;
    std::filesystem::path find_wine(const std::optional<std::filesystem::path>& wine) const;
    void stage_binaries(const std::filesystem::path& prefix) const;

    std::filesystem::path config_dir_;
    std::filesystem::path data_dir_;
    std::filesystem::path windows_binaries_dir_;
    std::vector<std::filesystem::path> search_path_;
    std::string user_name_;
    std::string dll_overrides_;
    std::filesystem::path wine_cache_dir_;
};

// A host path as Wine's Z: drive (the host root) names it.
std::string wine_drive_path(const std::filesystem::path& host_path);

// fumarole's own folder in the prefix, and how Windows names a file in it.
std::filesystem::path staged_folder(const std::filesystem::path& prefix);
std::string staged_path(const char* name);

// An app-info relative path (`bin\game.exe`) resolved under an install directory, matching the
// install's spelling case-insensitively as Windows does.
std::filesystem::path resolve_install_path(const std::filesystem::path& install,
                                           std::string_view relative);

// A Windows command line split into arguments by the rules of CommandLineToArgvW.
std::vector<std::string> split_command_line(std::string_view line);

} // namespace fumarole::launch
