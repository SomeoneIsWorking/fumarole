#include "launch/steam_host.h"

#include "launch/process_group.h"
#include "launch/stop_catcher.h"

#include <lucent/log.h>

#include <csignal>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace fumarole::launch {

namespace {

// A Linux libsteam_api finds Steam through `$HOME/.steam`: `steam.pid` must name a live process
// (`kill(pid, 0)`), and `SteamAPI_Init` loads `sdk64/steamclient.so` or `sdk32/steamclient.so`
// from there (read in Baba Is You's and Undertale's libsteam_api.so with Ghidra).
constexpr const char* kSteamDir = ".steam";
constexpr const char* kPidFile = "steam.pid";
constexpr const char* kSteamclient = "steamclient.so";
// fumarole's builds inside its `linux/` directory, named as Valve's are in a Steam install.
constexpr const char* kBuild64 = "linux64";
constexpr const char* kBuild32 = "linux32";

// `link` -> `target`, replacing a link that points elsewhere; a real file there is left alone.
void point_link(const std::filesystem::path& link, const std::filesystem::path& target) {
    std::error_code error;
    const std::filesystem::file_status status = std::filesystem::symlink_status(link, error);
    if (std::filesystem::is_symlink(status)) {
        if (std::filesystem::read_symlink(link) == target) {
            return;
        }
        std::filesystem::remove(link);
    } else if (std::filesystem::exists(status)) {
        return;
    }
    std::filesystem::create_symlink(target, link);
}

// The private home mirrors the user's: every entry but `.steam` is a link to the user's own, so
// saves and settings land where they would under Steam. Links to entries the user's home no
// longer has go; what the game made in the private home itself stays.
void mirror_home(const std::filesystem::path& home, const std::filesystem::path& user_home) {
    std::filesystem::create_directories(home);
    for (const std::filesystem::directory_entry& entry :
         std::filesystem::directory_iterator(user_home)) {
        const std::filesystem::path name = entry.path().filename();
        if (name != kSteamDir) {
            point_link(home / name, entry.path());
        }
    }
    for (const std::filesystem::directory_entry& entry :
         std::filesystem::directory_iterator(home)) {
        std::error_code error;
        if (entry.is_symlink(error) && entry.path().filename() != kSteamDir &&
            std::filesystem::read_symlink(entry.path()).parent_path() == user_home &&
            !std::filesystem::exists(entry.path(), error)) {
            std::filesystem::remove(entry.path());
        }
    }
}

// The live pid `steam.pid` names, else 0.
pid_t live_pid(const std::filesystem::path& file) {
    std::ifstream in(file);
    long pid = 0;
    if (!(in >> pid) || pid <= 0) {
        return 0;
    }
    return ::kill(static_cast<pid_t>(pid), 0) == 0 ? static_cast<pid_t>(pid) : 0;
}

// `steam.pid` naming this process while the game runs, removed after.
class PidFile {
  public:
    explicit PidFile(std::filesystem::path path) : path_(std::move(path)) {
        std::ofstream(path_, std::ios::trunc) << ::getpid() << '\n';
    }
    ~PidFile() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }
    PidFile(const PidFile&) = delete;
    PidFile& operator=(const PidFile&) = delete;

  private:
    std::filesystem::path path_;
};

} // namespace

std::filesystem::path game_executable(const std::filesystem::path& named) {
    return named;
}

SteamHostSetup steam_host_setup(const std::filesystem::path& binaries_dir,
                                const std::filesystem::path& data_dir, std::uint32_t app_id) {
    const std::filesystem::path steamclient = binaries_dir / kBuild64 / kSteamclient;
    if (!std::filesystem::is_regular_file(steamclient)) {
        throw std::runtime_error(steamclient.string() + " is missing; build the Linux steamclient");
    }
    if (!std::filesystem::is_regular_file(binaries_dir / kBuild32 / kSteamclient)) {
        lucent::warn("launch", "no 32-bit {} in {}; a 32-bit game will not find Steam",
                     kSteamclient, (binaries_dir / kBuild32).string());
    }
    const std::filesystem::path home = data_dir / "linux-home" / std::to_string(app_id);
    return {{"--steam-dir", binaries_dir.string(), "--home", home.string()}, {}};
}

int run_steam_host(const SteamHostRequest& request) {
    if (request.home.empty() || request.user_home.empty()) {
        throw std::runtime_error("steam-host on Linux needs --home and the user's HOME");
    }
    const std::filesystem::path home = std::filesystem::absolute(request.home);
    const std::filesystem::path user_home = std::filesystem::absolute(request.user_home);
    if (home == user_home) {
        throw std::runtime_error("steam-host's --home must not be the user's own home");
    }
    const std::filesystem::path steam = home / kSteamDir;
    if (pid_t running = live_pid(steam / kPidFile)) {
        throw std::runtime_error("another launch of this game (pid " + std::to_string(running) +
                                 ") is running; quit it first");
    }
    mirror_home(home, user_home);
    std::filesystem::create_directories(steam);
    const std::filesystem::path steam_dir = std::filesystem::absolute(request.steam_dir);
    point_link(steam / "sdk64", steam_dir / kBuild64);
    point_link(steam / "sdk32", steam_dir / kBuild32);
    PidFile pid_file(steam / kPidFile);

    StopCatcher catcher;
    pid_t child = start_in_own_group(request.game, {{"HOME", home.string()}});
    lucent::info("steam-host", "game running as pid {} with home {}: {}", child, home.string(),
                 request.game.front());
    int code = wait_passing_stops(child, -child, "the game");
    lucent::info("steam-host", "game exited with {}", code);
    return code;
}

} // namespace fumarole::launch
