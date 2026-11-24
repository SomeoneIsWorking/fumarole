#include "launch/wine_launch.h"

#include "fs/atomic_file.h"
#include "launch/wine_prefix.h"

#include <lucent/log.h>

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fumarole::launch {

namespace {

constexpr const char* kLauncher = "fumarole-launch.exe";
// Each staged name and the built file it is a copy of: the 32-bit steamclient also serves the
// Steam2 games that load steam.dll (its Steam2 exports, src/steamclient/exports.cpp).
constexpr std::pair<const char*, const char*> kBinaries[] = {
    {kLauncher, kLauncher},
    {"steamclient.dll", "steamclient.dll"},
    {"steamclient64.dll", "steamclient64.dll"},
    {"steam.dll", "steamclient.dll"}};
// Where the binaries sit inside the prefix, as Windows sees it.
constexpr const char* kStagedDir = "C:\\fumarole";
// Exit status of a child whose exec failed, as shells report it.
constexpr int kExecFailed = 127;
constexpr int kSignalBase = 128;
// The signals a launcher (openSU, a terminal) stops a game with.
constexpr std::array kStopSignals = {SIGTERM, SIGINT, SIGHUP};

// The stop signal that arrived while Wine ran, or 0.
volatile std::sig_atomic_t stop_signal = 0;

extern "C" void note_stop(int signal) {
    stop_signal = signal;
}

// Catches the stop signals while Wine runs, without SA_RESTART so waitpid returns, and puts the
// caller's handlers back when it goes.
class StopCatcher {
  public:
    StopCatcher() {
        stop_signal = 0;
        struct sigaction action {};
        action.sa_handler = note_stop;
        sigemptyset(&action.sa_mask);
        for (std::size_t i = 0; i < kStopSignals.size(); ++i) {
            ::sigaction(kStopSignals[i], &action, &previous_[i]);
        }
    }
    ~StopCatcher() {
        for (std::size_t i = 0; i < kStopSignals.size(); ++i) {
            ::sigaction(kStopSignals[i], &previous_[i], nullptr);
        }
    }
    StopCatcher(const StopCatcher&) = delete;
    StopCatcher& operator=(const StopCatcher&) = delete;

  private:
    std::array<struct sigaction, kStopSignals.size()> previous_{};
};

// Ends every process of the prefix's Wine session: the game and the services Wine started leave
// fumarole's process group (Wine double-forks each Windows process and wineserver calls setsid),
// so stopping the group alone leaves them running on macOS, where no cgroup holds them.
void end_wine_session(const WineCommand& command) {
    const std::filesystem::path wineserver = command.wine.parent_path() / "wineserver";
    std::error_code error;
    if (!std::filesystem::exists(wineserver, error)) {
        lucent::warn("launch", "app {}: no wineserver beside {}; the prefix's processes are left",
                     command.app_id, command.wine.string());
        return;
    }
    pid_t child = ::fork();
    if (child < 0) {
        lucent::warn("launch", "app {}: cannot run wineserver -k: {}", command.app_id,
                     std::strerror(errno));
        return;
    }
    if (child == 0) {
        ::setenv("WINEPREFIX", command.prefix.c_str(), 1);
        ::execl(wineserver.c_str(), wineserver.c_str(), "-k", static_cast<char*>(nullptr));
        ::_exit(kExecFailed);
    }
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    lucent::info("launch", "app {}: ended the prefix's Wine session (wineserver -k exited {})",
                 command.app_id, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// An app info path (`bin\game.exe`, `x64\`) under the install directory.
std::filesystem::path install_relative(const std::filesystem::path& install,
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
    return (install / portable).lexically_normal();
}

} // namespace

std::string wine_drive_path(const std::filesystem::path& host_path) {
    std::string path = "Z:" + std::filesystem::absolute(host_path).lexically_normal().string();
    for (char& c : path) {
        if (c == '/') {
            c = '\\';
        }
    }
    return path;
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
      user_name_(config.user_name()) {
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
    std::filesystem::path staged = prefix / "drive_c" / "fumarole";
    std::filesystem::create_directories(staged);
    for (const auto& [name, source] : kBinaries) {
        std::filesystem::path built = windows_binaries_dir_ / source;
        if (!std::filesystem::is_regular_file(built)) {
            throw std::runtime_error(built.string() + " is missing; build the Windows trees");
        }
        std::string bytes = read_file(built);
        std::filesystem::path target = staged / name;
        if (std::filesystem::is_regular_file(target) && read_file(target) == bytes) {
            continue;
        }
        // A rename, not an overwrite: a running game may have the old DLL mapped.
        fs::write_file_atomically(target, bytes, fs::kSharedFile);
        lucent::info("launch", "staged {}", target.string());
    }
}

WineCommand WineLauncher::prepare(const content::InstallRecord& record, const LaunchOption& option,
                                  const WineLaunchRequest& request) const {
    WineCommand command;
    command.app_id = record.app_id;
    command.wine = find_wine(request.wine);
    command.executable = install_relative(record.path, option.executable);
    if (!std::filesystem::is_regular_file(command.executable)) {
        throw std::runtime_error("launch option " + option.key + " names " + option.executable +
                                 ", which is not in " + record.path.string());
    }
    command.working_dir = option.working_dir.empty()
                              ? command.executable.parent_path()
                              : install_relative(record.path, option.working_dir);

    command.prefix = WinePrefix(data_dir_, record.app_id, user_name_).root();
    stage_binaries(command.prefix);

    command.log = std::filesystem::absolute(
        request.log.value_or(data_dir_ / "logs" / (std::to_string(record.app_id) + ".log")));
    std::filesystem::create_directories(command.log.parent_path());

    command.arguments = {std::string(kStagedDir) + "\\" + kLauncher,
                         wine_drive_path(command.executable)};
    for (std::string& argument : split_command_line(option.arguments)) {
        command.arguments.push_back(std::move(argument));
    }
    command.arguments.insert(command.arguments.end(), request.extra_arguments.begin(),
                             request.extra_arguments.end());

    command.environment = {
        {"WINEPREFIX", command.prefix.string()},
        // Gecko off: no install prompt when Wine populates a new prefix. Mono stays on: a .NET
        // game (Celeste) is an IL-only binary that needs mscoree, and the runner's own wine-mono
        // installs without a prompt.
        {"WINEDLLOVERRIDES", "mshtml="},
        {"FUMAROLE_CONFIG_DIR", std::filesystem::absolute(config_dir_).string()},
        {"FUMAROLE_DATA_DIR", std::filesystem::absolute(data_dir_).string()},
        {"SteamAppId", std::to_string(record.app_id)},
        {"LUCENT_LOG_FILE", wine_drive_path(command.log)},
    };
    return command;
}

int WineLauncher::run(const WineCommand& command) {
    std::string wine = command.wine.string();
    std::vector<std::string> arguments = command.arguments;
    std::vector<char*> argv;
    argv.push_back(wine.data());
    for (std::string& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    StopCatcher catcher;
    pid_t child = ::fork();
    if (child < 0) {
        throw std::runtime_error(std::string("cannot start Wine: ") + std::strerror(errno));
    }
    if (child == 0) {
        // Wine gets the default handlers and an open mask, whatever the caller set.
        sigset_t none;
        sigemptyset(&none);
        ::sigprocmask(SIG_SETMASK, &none, nullptr);
        for (int signal : kStopSignals) {
            ::signal(signal, SIG_DFL);
        }
        for (const auto& [name, value] : command.environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
        if (::chdir(command.working_dir.c_str()) == 0) {
            ::execv(wine.c_str(), argv.data());
        }
        ::_exit(kExecFailed);
    }
    lucent::info("launch", "app {}: Wine running as pid {}", command.app_id, child);
    int status = 0;
    bool stopped = false;
    while (::waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            throw std::runtime_error(std::string("waiting for Wine failed: ") +
                                     std::strerror(errno));
        }
        if (stop_signal != 0 && !stopped) {
            stopped = true;
            lucent::info("launch", "app {}: stopped by signal {}; ending its Wine session",
                         command.app_id, static_cast<int>(stop_signal));
            ::kill(child, static_cast<int>(stop_signal));
            end_wine_session(command);
        }
    }
    int code = stopped ? kSignalBase + static_cast<int>(stop_signal)
               : WIFEXITED(status) ? WEXITSTATUS(status)
                                   : kSignalBase + WTERMSIG(status);
    lucent::info("launch", "app {}: Wine exited with {}", command.app_id, code);
    return code;
}

} // namespace fumarole::launch
