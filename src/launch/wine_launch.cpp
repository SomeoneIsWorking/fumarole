#include "launch/wine_launch.h"

#include "fs/atomic_file.h"
#include "fs/file_lock.h"
#include "fs/read_file.h"
#include "launch/child_process.h"
#include "launch/dll_overrides.h"
#include "launch/fna_route.h"
#include "launch/launcher_contract.h"
#include "launch/popcap_wrapper.h"
#include "launch/prefix_update.h"
#include "launch/process_group.h"
#include "launch/program_maker_contract.h"
#include "launch/stop_catcher.h"
#include "launch/wine_desktop.h"
#include "launch/wine_prefix.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <stdexcept>

namespace fumarole::launch {

namespace {

// Each staged name and the built file it is a copy of: the 32-bit steamclient also serves the
// Steam2 games that load steam.dll (its Steam2 exports, src/steamclient/exports.cpp).
constexpr std::pair<const char*, const char*> kBinaries[] = {
    {kLauncherName, kLauncherName},        {kLauncher64Name, kLauncher64Name},
    {kSteamClientName, "steamclient.dll"}, {kSteamClient64Name, "steamclient64.dll"},
    {"steam.dll", "steamclient.dll"},      {kProgramMakerName, kProgramMakerName}};
// Where the binaries sit inside the prefix, as Windows sees it.
constexpr const char* kStagedDir = "C:\\fumarole";
constexpr int kSignalBase = 128;

// `scripts` as the launcher takes them (launcher_contract.h).
std::string script_list(const std::vector<content::InstallScript>& scripts) {
    std::string list;
    for (const content::InstallScript& entry : scripts) {
        list += (list.empty() ? "" : "|") + wine_drive_path(entry.script) + "|" +
                wine_drive_path(entry.install_dir);
    }
    return list;
}

// A name for one launch that no other launch in the prefix shares.
std::string launch_token(std::uint32_t app_id) {
    std::random_device random;
    return std::to_string(app_id) + "-" + std::to_string(::getpid()) + "-" +
           std::to_string(random());
}

// Ends the launch's own game through its launcher (`--stop`), and when that does not answer, kills
// the launcher, whose job then ends the game (KILL_ON_JOB_CLOSE). Nothing else in the prefix stops.
void stop_launch(const WineCommand& command, pid_t child, int signal) {
    int status = -1;
    try {
        status = run_and_wait(command.wine, command.stop_arguments, command.environment);
    } catch (const std::runtime_error& failure) {
        lucent::warn("launch", "app {}: cannot run the launcher's stop: {}", command.app_id,
                     failure.what());
    }
    lucent::info("launch", "app {}: stopped by signal {}; the launcher's stop exited {}",
                 command.app_id, signal, status);
    if (status != 0) {
        ::kill(child, SIGKILL);
    }
}
// The entry of `dir` named `name`, else one that differs in ASCII case only, as the folder spells
// it: a Mac's folders open either way.
std::optional<std::filesystem::path> entry_named(const std::filesystem::path& dir,
                                                 const std::string& name) {
    std::error_code error;
    std::optional<std::filesystem::path> folded;
    for (const std::filesystem::directory_entry& entry :
         std::filesystem::directory_iterator(dir, error)) {
        std::filesystem::path file = entry.path().filename();
        if (file == name) {
            return file;
        }
        if (!folded && lucent::text::ascii_iequals(file.string(), name)) {
            folded = file;
        }
    }
    return folded;
}

} // namespace

std::filesystem::path resolve_install_path(const std::filesystem::path& install,
                                           std::string_view relative) {
    std::string portable(relative);
    for (char& c : portable) {
        if (c == '\\') {
            c = '/';
        }
    }
    while (!portable.empty() && portable.back() == '/') {
        portable.pop_back();
    }
    // Windows names match regardless of case: `game.exe` is the install's `Game.exe`.
    std::filesystem::path resolved = install;
    for (const std::filesystem::path& part : std::filesystem::path(portable).lexically_normal()) {
        resolved /= entry_named(resolved, part.string()).value_or(part);
    }
    return resolved.lexically_normal();
}

std::string wine_drive_path(const std::filesystem::path& host_path) {
    std::string path = "Z:" + std::filesystem::absolute(host_path).lexically_normal().string();
    for (char& c : path) {
        if (c == '/') {
            c = '\\';
        }
    }
    return path;
}

std::filesystem::path staged_folder(const std::filesystem::path& prefix) {
    return prefix / "drive_c" / "fumarole";
}

std::string staged_path(const char* name) {
    return std::string(kStagedDir) + "\\" + name;
}

std::vector<std::string> split_command_line(std::string_view line) {
    std::vector<std::string> arguments;
    size_t i = 0;
    while (true) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        if (i == line.size()) {
            return arguments;
        }
        std::string argument;
        bool quoted = false;
        while (i < line.size() && (quoted || (line[i] != ' ' && line[i] != '\t'))) {
            size_t backslashes = 0;
            while (i < line.size() && line[i] == '\\') {
                ++backslashes;
                ++i;
            }
            if (i < line.size() && line[i] == '"') {
                // 2n backslashes before a quote are n and the quote delimits; 2n+1 escape it.
                argument.append(backslashes / 2, '\\');
                if (backslashes % 2 == 1) {
                    argument += '"';
                } else if (quoted && i + 1 < line.size() && line[i + 1] == '"') {
                    argument += '"';
                    ++i;
                } else {
                    quoted = !quoted;
                }
                ++i;
            } else {
                argument.append(backslashes, '\\');
                if (i < line.size() && (quoted || (line[i] != ' ' && line[i] != '\t'))) {
                    argument += line[i];
                    ++i;
                }
            }
        }
        arguments.push_back(std::move(argument));
    }
}

WineLauncher::WineLauncher(const Config& config)
    : config_dir_(config.config_dir()), data_dir_(config.data_dir()),
      windows_binaries_dir_(config.windows_binaries_dir()), search_path_(config.search_path()),
      user_name_(config.user_name()), dll_overrides_(config.dll_overrides()),
      wine_cache_dir_(config.wine_cache_dir()) {
}

std::filesystem::path
WineLauncher::find_wine(const std::optional<std::filesystem::path>& wine) const {
    std::filesystem::path name = wine.value_or("wine");
    if (name.has_parent_path()) {
        if (!std::filesystem::is_regular_file(name)) {
            throw std::runtime_error("no Wine at " + name.string());
        }
        return std::filesystem::absolute(name);
    }
    for (const std::filesystem::path& dir : search_path_) {
        std::filesystem::path candidate = dir / name;
        if (::access(candidate.c_str(), X_OK) == 0 && std::filesystem::is_regular_file(candidate)) {
            return candidate;
        }
    }
    throw std::runtime_error("no `" + name.string() + "` on PATH; pass --wine <path to wine>");
}

void WineLauncher::stage_binaries(const std::filesystem::path& prefix) const {
    std::filesystem::path staged = staged_folder(prefix);
    std::filesystem::create_directories(staged);
    for (const auto& [name, source] : kBinaries) {
        std::filesystem::path built = windows_binaries_dir_ / source;
        if (!std::filesystem::is_regular_file(built)) {
            throw std::runtime_error(built.string() + " is missing; build the Windows trees");
        }
        std::string bytes = fs::read_file(built);
        std::filesystem::path target = staged / name;
        if (std::filesystem::is_regular_file(target) && fs::read_file(target) == bytes) {
            continue;
        }
        // A rename, not an overwrite: a running game may have the old DLL mapped.
        fs::write_file_atomically(target, bytes, fs::kSharedFile);
        lucent::info("launch", "staged {}", target.string());
    }
}

WineCommand WineLauncher::prefix_command(const WineLaunchRequest& request) const {
    WineCommand command;
    command.wine = find_wine(request.wine);
    if (request.wrapper) {
        if (!std::filesystem::is_regular_file(*request.wrapper)) {
            throw std::runtime_error("no wrapper at " + request.wrapper->string());
        }
        command.wrapper = std::filesystem::absolute(*request.wrapper);
    }
    const WinePrefix prefix = WinePrefix::for_wine(data_dir_, user_name_, command.wine);
    command.prefix = prefix.root();
    command.environment = {
        {"WINEPREFIX", command.prefix.string()},
        // Gecko off: no install prompt when Wine populates a new prefix. Mono stays on: a .NET
        // game (Celeste) is an IL-only binary that needs mscoree, and the runner's own wine-mono
        // installs without a prompt.
        {kDllOverridesVariable, with_dll_overrides(dll_overrides_, "mshtml=")},
        // Proton's Wine loads any steamclient(64).dll as a front for a running Steam, with its
        // imports sent to ntdll; the SteamStub shell needs Valve's own to load as it is.
        {"PROTON_DISABLE_LSTEAMCLIENT", "1"},
        {"FUMAROLE_CONFIG_DIR", std::filesystem::absolute(config_dir_).string()},
        {"FUMAROLE_DATA_DIR", std::filesystem::absolute(data_dir_).string()},
    };
    // A Proton build keeps vkd3d, which its wined3d imports, outside Wine's own DLL directory,
    // and the prefix update installs only the DLLs on Wine's search path.
    const std::filesystem::path vkd3d = command.wine.parent_path().parent_path() / "lib" / "vkd3d";
    if (std::filesystem::is_directory(vkd3d)) {
        command.environment.emplace_back("WINEDLLPATH", vkd3d.string());
    }
    // Proton's Xalia is a .NET 4.8 program, which Microsoft's .NET 4.0 here cannot run.
    if (prefix.has_microsoft_mscoree()) {
        command.environment.emplace_back("PROTON_USE_XALIA", "0");
    }
    // Proton's default verb first waits for the prefix's wineserver to exit, which never happens
    // while another game or the prefix's owner holds it.
    if (command.wrapper) {
        command.environment.emplace_back("PROTON_VERB", "run");
    }
    return command;
}

void WineLauncher::ready_prefix(const WineCommand& command, bool owns_system_files) const {
    const WinePrefix prefix = WinePrefix::for_wine(data_dir_, user_name_, command.wine);
    std::filesystem::create_directories(command.prefix);
    // One start at a time sets the prefix up; the next finds it whole or completes it.
    const fs::FileLock lock(command.prefix / ".fumarole-lock");
    prefix.own_user_folders();
    stage_binaries(command.prefix);
    // The install scripts replace system files, which must not be links into the runner.
    if (owns_system_files) {
        prefix.own_system_files();
    }
    // A wrapper's own setup does more than Wine's, but would stop at Microsoft's mscoree.
    const bool microsoft_mscoree = prefix.has_microsoft_mscoree();
    const bool lacks_keys = prefix.lacks_carried_keys();
    if (lacks_keys || is_half_made(command) ||
        (prefix.needs_update(command.wine) && (microsoft_mscoree || !command.wrapper))) {
        update_prefix(command, microsoft_mscoree, wine_cache_dir_);
    }
    prefix.carry_keys();
}

WineCommand WineLauncher::ready(const WineLaunchRequest& request) const {
    WineCommand command = prefix_command(request);
    ready_prefix(command, false);
    return command;
}

WineCommand WineLauncher::prefix_session(const WineLaunchRequest& request) const {
    WineCommand command = ready(request);
    command.log = data_dir_ / "logs" / "prefix.log";
    std::filesystem::create_directories(command.log.parent_path());
    command.arguments = {staged_path(kLauncherName), kHoldPrefixArgument};
    command.working_dir = command.prefix;
    return command;
}

WineCommand WineLauncher::prepare(const content::InstallRecord& record, const LaunchOption& option,
                                  const WineLaunchRequest& request,
                                  const content::Redistributables& redistributables) const {
    WineCommand command = prefix_command(request);
    command.app_id = record.app_id;
    command.executable = resolve_install_path(record.path, option.executable);
    if (!std::filesystem::is_regular_file(command.executable)) {
        throw std::runtime_error("launch option " + option.key + " names " + option.executable +
                                 ", which is not in " + record.path.string());
    }
    command.working_dir = option.working_dir.empty()
                              ? command.executable.parent_path()
                              : resolve_install_path(record.path, option.working_dir);

    command.log = std::filesystem::absolute(
        request.log.value_or(data_dir_ / "logs" / (std::to_string(record.app_id) + ".log")));
    std::filesystem::create_directories(command.log.parent_path());

    command.token = launch_token(record.app_id);
    command.stop_arguments = {staged_path(kLauncherName), kStopArgument, command.token};
    command.environment.insert(command.environment.end(),
                               {{"SteamAppId", std::to_string(record.app_id)},
                                {kLogFileVariable, wine_drive_path(command.log)},
                                {kAppInstallDirVariable, wine_drive_path(record.path)},
                                {kAppBuildIdVariable, record.build_id},
                                {kLaunchTokenVariable, command.token}});
    if (request.owned) {
        command.environment.emplace_back(kStartChannelVariable, "1");
    }
    if (!redistributables.own.empty()) {
        command.environment.emplace_back(kRegistryScriptsVariable,
                                         script_list(redistributables.own));
        command.environment.emplace_back(kAppLanguageVariable, record.platform.language);
    }
    if (!redistributables.scripts.empty()) {
        command.environment.emplace_back(kInstallScriptsVariable,
                                         script_list(redistributables.scripts));
        command.environment.emplace_back(kGameVariable, wine_drive_path(command.executable));
    }
    ready_prefix(command, !redistributables.scripts.empty());

    // A SteamStub strong-mode game runs in the launcher's shell mode: a same-bitness launcher
    // (64-bit here, since such detection is 64-bit only) gives the game a view of ActiveProcess
    // naming the genuine steamclient and injects fumarole's. The genuine directory is passed as a
    // Wine path.
    const char* launcher = kLauncherName;
    if (request.genuine_steamclient_dir) {
        command.environment.emplace_back(kGenuineSteamclientDirVariable,
                                         wine_drive_path(*request.genuine_steamclient_dir));
        launcher = kLauncher64Name;
    }
    command.arguments = {staged_path(launcher)};
    // An XNA game on a runner with FNA starts through FNA's loader, its files left as shipped.
    if (const std::optional<FnaRoute> fna = fna_route(command)) {
        command.arguments.push_back(wine_drive_path(fna->loader));
        command.environment.insert(command.environment.end(), fna->environment.begin(),
                                   fna->environment.end());
    }
    command.arguments.push_back(wine_drive_path(command.executable));
    for (std::string& argument : split_command_line(option.arguments)) {
        command.arguments.push_back(std::move(argument));
    }
    command.arguments.insert(command.arguments.end(), request.extra_arguments.begin(),
                             request.extra_arguments.end());
    if (popcap_wrapper_needs_changedir(record.path) &&
        std::ranges::find(command.arguments, kChangedirArgument) == command.arguments.end()) {
        lucent::info("launch", "app {}: PopCap's wrapper, given {}", command.app_id,
                     kChangedirArgument);
        command.arguments.emplace_back(kChangedirArgument);
    }
    if (request.desktop) {
        command.arguments = in_wine_desktop(*request.desktop, std::move(command.arguments));
    }
    return command;
}

int WineLauncher::run(const WineCommand& command) {
    std::vector<std::string> words{command.wrapper.value_or(command.wine).string()};
    words.insert(words.end(), command.arguments.begin(), command.arguments.end());
    StopCatcher catcher;
    const pid_t child = start_child(words, command.environment, command.working_dir.string());
    lucent::info("launch", "app {}: Wine running as pid {}", command.app_id, child);
    int status = 0;
    bool stopped = false;
    while (::waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            throw std::runtime_error(std::string("waiting for Wine failed: ") +
                                     std::strerror(errno));
        }
        if (StopCatcher::signal() != 0 && !stopped) {
            stopped = true;
            stop_launch(command, child, StopCatcher::signal());
        }
    }
    int code = stopped             ? kSignalBase + StopCatcher::signal()
               : WIFEXITED(status) ? WEXITSTATUS(status)
                                   : kSignalBase + WTERMSIG(status);
    lucent::info("launch", "app {}: Wine exited with {}", command.app_id, code);
    return code;
}

} // namespace fumarole::launch
