// fumarole's installs in the Steam client's libraries, with made-up games in a made-up Steam: where
// a build goes, the manifest Steam reads, one install seen by both, uninstall, and a move stopped
// at any point.
#include "content/install_move.h"
#include "content/install_removal.h"
#include "content/installs.h"
#include "content/platform.h"
#include "fs/folder_copy.h"
#include "fs/read_file.h"

#include <algorithm>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fumarole::content {

namespace {

namespace stdfs = std::filesystem;

constexpr std::uint32_t kGame = 4100;
constexpr std::uint32_t kWindowsDepot = 4101;
constexpr std::uint32_t kLinuxDepot = 4103;
constexpr std::uint64_t kManifest = 7000000000000000001;
constexpr const char* kSave = "Saves/slot1.sav";

class Checks {
  public:
    void expect(bool holds, const char* what) {
        if (!holds) {
            std::fprintf(stderr, "failed: %s\n", what);
            ++failed_;
        }
    }
    template <class Error, class Call> void refuses(const Call& call, const char* what) {
        try {
            call();
        } catch (const Error&) {
            return;
        }
        expect(false, what);
    }
    int status() const {
        return failed_ == 0 ? 0 : 1;
    }

  private:
    int failed_ = 0;
};

void write(const stdfs::path& path, const std::string& bytes) {
    stdfs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
}

// The game's files, as its depot's manifest lists them.
std::vector<std::pair<std::string, std::string>> game_files() {
    std::vector<std::pair<std::string, std::string>> files{{"Game.exe", "MZ game"},
                                                           {"setup/install.vdf", "script"}};
    for (int i = 0; i < 24; ++i) {
        files.emplace_back("Data/part" + std::to_string(i) + ".pak",
                           std::string(200000 + i, static_cast<char>('a' + i)));
    }
    return files;
}

std::uint64_t game_size() {
    std::uint64_t size = 0;
    for (const auto& [name, bytes] : game_files()) {
        size += bytes.size();
    }
    return size;
}

void put_game(const stdfs::path& folder) {
    for (const auto& [name, bytes] : game_files()) {
        write(folder / name, bytes);
    }
}

bool whole(const stdfs::path& folder) {
    for (const auto& [name, bytes] : game_files()) {
        if (!stdfs::is_regular_file(folder / name) || fs::read_file(folder / name) != bytes) {
            return false;
        }
    }
    return true;
}

void add_section(std::string& out, std::uint32_t magic, const std::string& body) {
    const std::array<std::uint32_t, 2> head{magic, static_cast<std::uint32_t>(body.size())};
    out.append(reinterpret_cast<const char*>(head.data()), sizeof head);
    out += body;
}

Manifest game_manifest(std::uint32_t depot) {
    ContentManifestPayload payload;
    for (const auto& [name, bytes] : game_files()) {
        FileMapping& file = *payload.add_mappings();
        std::string windows = name;
        std::ranges::replace(windows, '/', '\\');
        file.set_filename(windows);
        file.set_size(bytes.size());
        file.set_flags(name.ends_with(".vdf") ? kFileFlagInstallScript : 0);
    }
    ContentManifestMetadata metadata;
    metadata.set_depot_id(depot);
    metadata.set_gid_manifest(kManifest);
    std::string out;
    add_section(out, 0x71F617D0, payload.SerializeAsString());
    add_section(out, 0x1F4812BE, metadata.SerializeAsString());
    const std::uint32_t end = 0x32C415AB;
    out.append(reinterpret_cast<const char*>(&end), sizeof end);
    return Manifest::parse(
        std::span(reinterpret_cast<const std::uint8_t*>(out.data()), out.size()));
}

// A Steam with a library of its own and one on another folder, and fumarole's data beside it.
struct Machine {
    explicit Machine(stdfs::path dir) : root(std::move(dir)) {
        stdfs::remove_all(root);
        stdfs::create_directories(home() / "steamapps" / "common");
        stdfs::create_directories(second() / "steamapps" / "common");
        write(home() / "steamapps" / "libraryfolders.vdf",
              "\"libraryfolders\"\n{\n\"0\"\n{\n\"path\" \"" + home().string() +
                  "\"\n}\n\"1\"\n{\n\"path\" \"/nowhere/SteamLibrary\"\n}\n\"2\"\n{\n\"path\" \"" +
                  second().string() + "\"\n}\n}\n");
    }
    stdfs::path home() const {
        return root / "Steam";
    }
    stdfs::path second() const {
        return root / "Second" / "SteamLibrary";
    }
    stdfs::path data() const {
        return root / "data";
    }
    Installs installs() const {
        return {InstallStore(data()), SteamLibraries(
                                          {home()}, root / "config" / "library",
                                          [this] {
                                              return steam_runs;
                                          },
                                          system)};
    }
    // Steam's manifest of the game, as another client wrote it.
    void steam_has(const stdfs::path& library, std::uint32_t depot, const std::string& build,
                   unsigned flags = 4) const {
        write(steam_manifest_path(library, kGame),
              "\"AppState\"\n{\n\t\"appid\"\t\t\"4100\"\n\t\"universe\"\t\t\"1\"\n\t\"name\"\t\t"
              "\"Made Up\"\n\t\"StateFlags\"\t\t\"" +
                  std::to_string(flags) +
                  "\"\n\t\"installdir\"\t\t\"MadeUp\"\n\t\"LastPlayed\"\t\t\"1700000000\"\n"
                  "\t\"buildid\"\t\t\"" +
                  build +
                  "\"\n\t\"LastOwner\"\t\t\"42\"\n\t\"BytesToDownload\"\t\t\"9\"\n"
                  "\t\"InstalledDepots\"\n\t{\n\t\t\"" +
                  std::to_string(depot) +
                  "\"\n\t\t{\n\t\t\t\"manifest\"\t\t\"5\"\n\t\t\t\"size\"\t\t\"6\"\n\t\t}\n\t}\n"
                  "\t\"UserConfig\"\n\t{\n\t\t\"language\"\t\t\"turkish\"\n\t}\n}\n");
    }

    stdfs::path root;
    bool steam_runs = false;
    // Whose Steam it is; a Mac's runs no Windows builds.
    std::string system = "linux";
};

// The game's Windows build, which ships for `systems`.
InstallRecord windows_build(const stdfs::path& path, const char* systems) {
    InstallRecord record;
    record.app_id = kGame;
    record.name = "Made Up";
    record.path = path;
    record.platform.os = "windows";
    record.build_id = "100";
    record.complete = true;
    record.depots = {{.depot_id = kWindowsDepot,
                      .manifest_id = kManifest,
                      .size = game_size(),
                      .oslist = "windows"}};
    record.facts = {.install_dir = "MadeUp",
                    .oslist = systems,
                    .valve_tool = {},
                    .owner = 76561190000000000,
                    .shared = {{.depot_id = 228990, .app_id = 228980}}};
    return record;
}

// The game's record, which has to be there.
InstallRecord recorded(const Installs& installs, const char* os) {
    std::optional<InstallRecord> record = installs.load(kGame, os);
    if (!record) {
        throw std::runtime_error("the game has no record");
    }
    return std::move(*record);
}

// The build Steam's manifest in `library` names; empty without one.
std::string steam_build(const stdfs::path& library) {
    const std::optional<SteamInstall> install = read_steam_install(library, kGame);
    return install ? install->build_id : std::string();
}

void placing(Checks& checks, const Machine& machine) {
    const Installs installs = machine.installs();
    const SteamLibraries& libraries = installs.libraries();
    InstallRecord game = windows_build({}, "windows");
    checks.expect(libraries.all().size() == 2, "a library that is not there is left out");
    checks.expect(libraries.place(game, std::nullopt) == common_folder(machine.home()) / "MadeUp",
                  "a new install goes to Steam's own library first");
    libraries.choose_default(machine.second());
    checks.expect(libraries.place(game, std::nullopt) == common_folder(machine.second()) / "MadeUp",
                  "and to the chosen one once there is one");
    checks.expect(libraries.place(game, machine.home()) == common_folder(machine.home()) / "MadeUp",
                  "and to the one asked for before both");
    checks.refuses<std::runtime_error>(
        [&] {
            libraries.place(game, machine.root);
        },
        "a folder that is no library is refused");

    game.facts.oslist = "windows,macos,linux";
    checks.expect(!libraries.keeps(game), "Steam would replace a Windows build by the native");
    checks.expect(libraries.folder_in(machine.home(), game).filename() == "MadeUp (windows)",
                  "so it gets a folder of its own");
    game.facts.valve_tool = "proton-stable";
    checks.expect(libraries.keeps(game), "unless Valve runs the game with Proton");
    write(machine.home() / "config" / "config.vdf",
          "\"InstallConfigStore\"{\"Software\"{\"Valve\"{\"Steam\"{\"CompatToolMapping\"{"
          "\"4100\"{\"name\" \"steamlinuxruntime_sniper\"}}}}}}");
    checks.expect(!libraries.keeps(game), "but the player's own choice goes first");
    game.facts.valve_tool = {};
    write(machine.home() / "config" / "config.vdf",
          "\"InstallConfigStore\"{\"Software\"{\"Valve\"{\"Steam\"{\"CompatToolMapping\"{"
          "\"4100\"{\"name\" \"GE-Proton11-16\"}}}}}}");
    checks.expect(libraries.keeps(game), "and may be Proton");
    stdfs::remove_all(machine.home() / "config");

    game.facts.oslist = "windows,linux";
    machine.steam_has(machine.home(), kLinuxDepot, "100");
    checks.expect(!libraries.keeps(game), "Steam has the native build");
    game.path = common_folder(machine.home()) / "MadeUp";
    checks.refuses<std::runtime_error>(
        [&] {
            libraries.check_folder(game);
        },
        "whose folder is not the Windows build's");
    machine.steam_has(machine.home(), kWindowsDepot, "100");
    checks.expect(libraries.place(game, machine.second()) ==
                      common_folder(machine.home()) / "MadeUp",
                  "a build Steam has is installed where it is");
}

void one_install(Checks& checks, Machine& machine) {
    const Installs installs = machine.installs();
    const SteamLibraries& libraries = installs.libraries();
    const stdfs::path folder = common_folder(machine.second()) / "MadeUp";
    const stdfs::path manifest = steam_manifest_path(machine.second(), kGame);
    installs.store().save_manifest(game_manifest(kWindowsDepot));
    put_game(folder);
    InstallRecord game = windows_build(folder, "windows");

    machine.steam_has(machine.second(), kWindowsDepot, "90");
    game.steam_state = libraries.state_at(kGame, folder);
    game.platform.language = "turkish";
    libraries.withdraw(kGame, folder);
    checks.expect(!stdfs::exists(manifest), "an unfinished update leaves Steam no manifest");
    checks.expect(libraries.publish(game, installs.install_scripts(game)) == SteamView::Shared,
                  "a finished one gives it back");
    installs.store().save(game);
    const kv::Node state = kv::parse_text(fs::read_file(manifest)).children.front();
    InstallRecord steams = game;
    steams.steam_state = state;
    for (InstalledDepot& depot : steams.depots) {
        depot.manifest_id = 1;
    }
    checks.expect(installs.install_scripts(steams).at(kWindowsDepot) == "setup\\install.vdf",
                  "a build Steam installed has the scripts Steam's record names");
    std::string keys;
    for (const kv::Node& child : state.children) {
        keys += child.key + " ";
    }
    checks.expect(keys == "appid universe name StateFlags installdir LastUpdated LastPlayed "
                          "SizeOnDisk StagingSize buildid LastOwner DownloadType "
                          "AutoUpdateBehavior AllowOtherDownloadsWhileRunning ScheduledAutoUpdate "
                          "InstalledDepots InstallScripts SharedDepots UserConfig MountedConfig ",
                  "the manifest has Steam's keys in Steam's order");
    checks.expect(state.text("StateFlags") == "4" && state.text("buildid") == "100" &&
                      state.text("installdir") == "MadeUp" &&
                      state.text("SizeOnDisk") == std::to_string(game_size()) &&
                      state.text("InstalledDepots/4101/manifest") == std::to_string(kManifest) &&
                      state.text("InstallScripts/4101") == "setup\\install.vdf" &&
                      state.text("SharedDepots/228990") == "228980",
                  "the manifest says the finished build");
    checks.expect(state.text("LastPlayed") == "1700000000" && state.text("LastOwner") == "42" &&
                      state.text("MountedConfig/language") == "turkish",
                  "and keeps what Steam knew");

    checks.expect(installs.all().size() == 1 && installs.steam_only().empty() &&
                      installs.all()[0].in_steam(),
                  "the two records are one install");
    machine.steam_has(machine.second(), kWindowsDepot, "120");
    checks.expect(recorded(installs, "").build_id == "120" &&
                      recorded(installs, "").depots[0].manifest_id == 5,
                  "an update by Steam is seen");
    machine.steam_has(machine.second(), kLinuxDepot, "120");
    checks.expect(!installs.load(kGame, "windows") && installs.steam_only().size() == 1,
                  "a build Steam put in its place is Steam's");
    stdfs::remove(manifest);
    checks.expect(!installs.load(kGame, ""), "an uninstall by Steam is seen");
    checks.expect(installs.forget_gone(kGame, "") == 1 && installs.store().all().empty(),
                  "and its record can go");

    machine.steam_runs = true;
    checks.expect(libraries.publish(game, {}) == SteamView::SharedAtNextStart &&
                      stdfs::exists(manifest),
                  "a new game waits for the running Steam's next start");
    checks.refuses<SteamRunning>(
        [&] {
            libraries.check_idle(kGame, folder);
        },
        "what a running Steam has is not changed");
    checks.expect(libraries.publish(game, {}) == SteamView::Held && !game.in_steam(),
                  "nor is its manifest");
    machine.steam_runs = false;
    machine.steam_has(machine.second(), kWindowsDepot, "100", 1026);
    checks.refuses<std::runtime_error>(
        [&] {
            libraries.check_idle(kGame, folder);
        },
        "nor what Steam has begun to download");
}

// A Mac's Steam downloads no Windows builds, so those are never its games.
void on_a_mac(Checks& checks, Machine& machine) {
    machine.system = "macos";
    const Installs installs = machine.installs();
    const SteamLibraries& libraries = installs.libraries();
    InstallRecord game = windows_build({}, "windows");
    const stdfs::path folder = common_folder(machine.home()) / "MadeUp (windows)";
    checks.expect(libraries.place(game, std::nullopt) == folder,
                  "on a Mac a Windows build gets a folder of its own");
    installs.store().save_manifest(game_manifest(kWindowsDepot));
    put_game(folder);
    game.path = folder;
    checks.expect(libraries.publish(game, {}) == SteamView::None &&
                      !stdfs::exists(steam_manifest_path(machine.home(), kGame)),
                  "and Steam is told of none");
    installs.store().save(game);
    const stdfs::path steams = common_folder(machine.home()) / "MadeUp";
    write(steams / "Game.app", "Steam's");
    machine.steam_has(machine.home(), kLinuxDepot, "100");
    machine.steam_runs = true;
    uninstall(installs, recorded(installs, ""));
    checks.expect(!stdfs::exists(folder) && fs::read_file(steams / "Game.app") == "Steam's" &&
                      stdfs::exists(steam_manifest_path(machine.home(), kGame)),
                  "its uninstall leaves the game a running Steam has");

    game = windows_build(steams, "macos");
    game.platform.os = "macos";
    game.depots[0].depot_id = kLinuxDepot;
    game.depots[0].manifest_id = 5;
    installs.store().save_manifest(game_manifest(kLinuxDepot));
    installs.store().save(game);
    checks.refuses<SteamRunning>(
        [&] {
            uninstall(installs, game);
        },
        "a Mac build a running Steam has is not uninstalled");
    checks.expect(stdfs::exists(steams / "Game.app"), "and stays");
}

void uninstalling(Checks& checks, Machine& machine) {
    const Installs installs = machine.installs();
    const stdfs::path folder = common_folder(machine.second()) / "MadeUp";
    write(machine.second() / "steamapps" / "compatdata" / "4100" / "version", "11");
    write(machine.second() / "steamapps" / "workshop" / "appworkshop_4100.acf", "items");
    const std::vector<fs::FolderEntry> before = fs::list_folder(machine.second());
    installs.store().save_manifest(game_manifest(kWindowsDepot));
    const auto install = [&] {
        put_game(folder);
        InstallRecord game = windows_build(folder, "windows");
        installs.libraries().publish(game, {});
        installs.store().save(game);
    };
    install();
    machine.steam_runs = true;
    checks.refuses<SteamRunning>(
        [&] {
            uninstall(installs, recorded(installs, ""));
        },
        "a game a running Steam has is not uninstalled");
    checks.expect(whole(folder) && installs.load(kGame, ""), "and stays whole");
    machine.steam_runs = false;
    uninstall(installs, recorded(installs, ""));
    checks.expect(fs::list_folder(machine.second()) == before && installs.all().empty(),
                  "an uninstall leaves the library as it was");
    install();
    write(folder / kSave, "progress");
    uninstall(installs, recorded(installs, ""));
    checks.expect(fs::read_file(folder / kSave) == "progress" &&
                      !stdfs::exists(steam_manifest_path(machine.second(), kGame)),
                  "a save stays");
}

InstallRecord installed_in_apps(const Machine& machine, const Installs& installs,
                                const char* systems) {
    const stdfs::path folder = machine.data() / "apps" / "windows" / "MadeUp";
    installs.store().save_manifest(game_manifest(kWindowsDepot));
    put_game(folder);
    write(folder / kSave, "progress");
    stdfs::create_directories(folder / "Empty");
    stdfs::create_symlink("Game.exe", folder / "link.exe");
    installs.store().save(windows_build(folder, systems));
    return recorded(installs, "windows");
}

bool moved_whole(const Installs& installs, const stdfs::path& from, const stdfs::path& to) {
    const std::optional<InstallRecord> record = installs.load(kGame, "windows");
    return record && record->path == to && record->moving_to.empty() &&
           record->moved_from.empty() && whole(to) && fs::read_file(to / kSave) == "progress" &&
           stdfs::is_directory(to / "Empty") &&
           stdfs::read_symlink(to / "link.exe") == "Game.exe" && !stdfs::exists(from);
}

void moving(Checks& checks, Machine& machine) {
    const Installs installs = machine.installs();
    const stdfs::path from = machine.data() / "apps" / "windows" / "MadeUp";
    const stdfs::path to = common_folder(machine.second()) / "MadeUp";
    MoveReport report = InstallMove(installs).to_library(
        installed_in_apps(machine, installs, "windows"), machine.second());
    checks.expect(report.steam == SteamView::Shared && moved_whole(installs, from, to),
                  "a move on one drive");
    checks.expect(steam_build(machine.second()) == "100", "ends in Steam's library");

    const stdfs::path home = common_folder(machine.home()) / "MadeUp";
    machine.steam_runs = true;
    checks.refuses<SteamRunning>(
        [&] {
            InstallMove(installs).to_library(recorded(installs, ""), machine.home());
        },
        "a running Steam's game is not moved");
    machine.steam_runs = false;
    // A folder already there has the move copy, as it does between drives.
    stdfs::create_directories(home);
    report = InstallMove(installs).to_library(recorded(installs, ""), machine.home());
    checks.expect(moved_whole(installs, to, home) && report.bytes_copied > game_size() &&
                      !stdfs::exists(steam_manifest_path(machine.second(), kGame)) &&
                      read_steam_install(machine.home(), kGame),
                  "a move by copy between Steam's libraries takes the manifest along");

    // A copy made beforehand is taken when it is the same, and refused when it is not.
    stdfs::copy(home, to, stdfs::copy_options::recursive | stdfs::copy_options::copy_symlinks);
    write(to / "Game.exe", "MZ other");
    checks.refuses<std::runtime_error>(
        [&] {
            InstallMove(installs).to_library(recorded(installs, ""), machine.second());
        },
        "a folder that differs is not written over");
    checks.expect(fs::read_file(to / "Game.exe") == "MZ other" && whole(home) &&
                      recorded(installs, "").moving_to.empty(),
                  "and nothing changed");
    write(to / "Game.exe", "MZ game");
    report = InstallMove(installs).to_library(recorded(installs, ""), machine.second());
    checks.expect(moved_whole(installs, home, to) && report.bytes_copied == 0,
                  "a copy made beforehand is taken");
}

void other_builds(Checks& checks, Machine& machine) {
    const Installs installs = machine.installs();
    machine.steam_has(machine.second(), kLinuxDepot, "100");
    write(common_folder(machine.second()) / "MadeUp" / "Game.x86_64", "ELF");
    const std::string before = fs::read_file(steam_manifest_path(machine.second(), kGame));
    const MoveReport report = InstallMove(installs).to_library(
        installed_in_apps(machine, installs, "windows,linux"), machine.second());
    checks.expect(report.steam == SteamView::None &&
                      report.record.path.filename() == "MadeUp (windows)" &&
                      whole(report.record.path),
                  "the Windows build goes beside Steam's Linux one");
    checks.expect(fs::read_file(steam_manifest_path(machine.second(), kGame)) == before &&
                      fs::read_file(common_folder(machine.second()) / "MadeUp" / "Game.x86_64") ==
                          "ELF",
                  "which stays as it was");
    checks.expect(installs.all().size() == 1 && installs.steam_only().size() == 1,
                  "and the two are two installs");
}

// Runs the move in a child killed after `after`, unless `stop_it` is false; whether it finished.
bool move_killed(const Machine& machine, const stdfs::path& library,
                 std::chrono::microseconds after, bool stop_it = true) {
    const pid_t child = ::fork();
    if (child == 0) {
        int status = 1;
        try {
            const Installs installs = machine.installs();
            InstallMove(installs).to_library(recorded(installs, "windows"), library);
            status = 0;
        } catch (const std::exception& failure) {
            std::fprintf(stderr, "move: %s\n", failure.what());
        }
        ::_exit(status);
    }
    if (stop_it) {
        // macOS stretches a sleep this short several times over.
        const auto stop_at = std::chrono::steady_clock::now() + after;
        while (std::chrono::steady_clock::now() < stop_at) {
            std::this_thread::yield();
        }
        ::kill(child, SIGKILL);
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void stopped_moves(Checks& checks, const Machine& machine) {
    const Installs installs = machine.installs();
    installed_in_apps(machine, installs, "windows");
    stdfs::path library = machine.second();
    // A folder in the way makes each move a copy, as in the rounds below.
    stdfs::create_directories(common_folder(library) / "MadeUp");
    const auto started = std::chrono::steady_clock::now();
    checks.expect(move_killed(machine, library, std::chrono::microseconds::zero(), false),
                  "a move left alone gets through");
    const auto whole_move = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - started);
    library = machine.home();
    // A tenth of a move, however fast the machine is.
    const std::chrono::microseconds step = std::max(whole_move / 10, std::chrono::microseconds(50));
    int stops = 0;
    // Each move is stopped a little later than the last, over and over until it gets through.
    for (int round = 0; round < 6; ++round) {
        const stdfs::path from = recorded(installs, "windows").path;
        const stdfs::path to = common_folder(library) / "MadeUp";
        stdfs::create_directories(to);
        std::chrono::microseconds after = step * round / 6;
        while (!move_killed(machine, library, after)) {
            ++stops;
            after += step;
            const std::optional<InstallRecord> record = installs.load(kGame, "windows");
            checks.expect(record && record->complete && whole(record->path) &&
                              fs::read_file(record->path / kSave) == "progress",
                          "a stopped move leaves a whole install where the record says");
            const std::optional<SteamInstall> steam = installs.libraries().find(kGame);
            checks.expect(!steam || whole(steam->path), "and Steam no broken one");
        }
        checks.expect(moved_whole(installs, from, to), "and running it again finishes it");
        library = library == machine.second() ? machine.home() : machine.second();
    }
    std::printf("moves stopped %d times\n", stops);
    checks.expect(stops > 20, "moves were stopped");
}

void depot_targets(Checks& checks) {
    const auto depot = [](const char* config) {
        return kv::parse_text(std::string("\"config\"{") + config + "}");
    };
    const Platform windows{.os = "windows"};
    checks.expect(targets(depot("\"oslist\" \"windows\" \"realm\" \"steamglobal\""), windows),
                  "a depot for the world's Steam is installed");
    checks.expect(!targets(depot("\"realm\" \"steamchina\""), windows),
                  "one for Steam China is not");
}

void steam_build_system(Checks& checks) {
    SteamInstall install;
    install.depots.push_back({.depot_id = 11});
    const auto system = [&install](const char* info) {
        return record_of(install, kv::parse_text(info)).platform.os;
    };
    checks.expect(system("\"depots\"{\"11\"{}}") == "windows",
                  "Steam's install of an app that names no system is a Windows one");
    checks.expect(system("\"common\"{\"oslist\" \"macos\"} \"depots\"{\"11\"{}}") == "macos",
                  "of one that names a system, that one");
    checks.expect(system("\"common\"{\"oslist\" \"windows,linux\"} \"depots\"{\"11\"{}}") ==
                      host_os(),
                  "of one that names several, the host's");
}

int run(const stdfs::path& dir) {
    Checks checks;
    steam_build_system(checks);
    depot_targets(checks);
    Machine placed(dir / "placing");
    placing(checks, placed);
    Machine shared(dir / "one-install");
    one_install(checks, shared);
    Machine mac(dir / "mac");
    on_a_mac(checks, mac);
    Machine removed(dir / "uninstalling");
    uninstalling(checks, removed);
    Machine moved(dir / "moving");
    moving(checks, moved);
    Machine both(dir / "other-builds");
    other_builds(checks, both);
    const Machine stopped(dir / "stopped-moves");
    stopped_moves(checks, stopped);
    return checks.status();
}

} // namespace

} // namespace fumarole::content

int main(int argc, char** argv) {
    try {
        return argc == 2 ? fumarole::content::run(std::filesystem::absolute(argv[1])) : 2;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s\n", failure.what());
        return 1;
    }
}
