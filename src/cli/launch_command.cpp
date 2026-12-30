#include "cli/launch_command.h"

#include "account/licences.h"
#include "account/product_info.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cli/arguments.h"
#include "cli/cloud_command.h"
#include "cli/installs_here.h"
#include "cli/launch_session.h"
#include "cli/steam_made_game.h"
#include "content/installer.h"
#include "content/installs.h"
#include "content/redistributables.h"
#include "launch/launch_option.h"
#include "launch/native_launch.h"
#include "launch/program_not_made.h"
#include "launch/session_gate.h"
#include "launch/steam_only.h"
#include "launch/steamstub_shell.h"
#include "launch/wine_desktop.h"
#include "workshop/item_sync.h"
#include "workshop/published_files.h"

#include <lucent/log.h>
#include <lucent/text.h>
#include <lucent/wine_prefix.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <future>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace fumarole::cli {

namespace {

// What `launch --json` prints: the command to run and how; `prefix` is empty for a native game.
struct LaunchJson {
    std::uint32_t app_id = 0;
    std::string os;
    std::filesystem::path executable;
    std::filesystem::path working_dir;
    std::filesystem::path prefix;
    std::filesystem::path log;
    std::filesystem::path program;
    std::vector<std::string> arguments;
    std::vector<std::pair<std::string, std::string>> environment;
    // Under Wine: the launch's token and the command (run with `environment`) that ends its game.
    std::string token;
    std::vector<std::string> stop_command;
};

void print_launch_json(const LaunchJson& command,
                       const std::vector<cloud::PendingOperation>& pending) {
    std::string out = "{\"app_id\":" + std::to_string(command.app_id) +
                      ",\"os\":" + lucent::text::json_quote(command.os) +
                      ",\"executable\":" + lucent::text::json_quote(command.executable.string()) +
                      ",\"working_dir\":" + lucent::text::json_quote(command.working_dir.string()) +
                      ",\"prefix\":" + lucent::text::json_quote(command.prefix.string()) +
                      ",\"log\":" + lucent::text::json_quote(command.log.string()) +
                      ",\"command\":[" + lucent::text::json_quote(command.program.string());
    for (const std::string& argument : command.arguments) {
        out += "," + lucent::text::json_quote(argument);
    }
    out += "],\"env\":{";
    for (size_t i = 0; i < command.environment.size(); ++i) {
        out += (i == 0 ? "" : ",");
        out += lucent::text::json_quote(command.environment[i].first) + ":" +
               lucent::text::json_quote(command.environment[i].second);
    }
    out += "},\"token\":" + lucent::text::json_quote(command.token) + ",\"stop_command\":[";
    for (size_t i = 0; i < command.stop_command.size(); ++i) {
        out += (i == 0 ? "" : ",") + lucent::text::json_quote(command.stop_command[i]);
    }
    out += "],\"pending_remote_operations\":[";
    for (size_t i = 0; i < pending.size(); ++i) {
        out += (i == 0 ? "" : ",");
        out += "{\"operation\":" + std::to_string(pending[i].operation) +
               ",\"machine_name\":" + lucent::text::json_quote(pending[i].machine_name) +
               ",\"updated\":" + std::to_string(pending[i].updated) + "}";
    }
    out += "]}";
    std::printf("%s\n", out.c_str());
}

// This OS's own build (macOS on macOS, Linux on Linux), which runs without Wine.
bool runs_natively(const content::InstallRecord& record) {
    return record.platform.os == launch::native_os();
}

// Windows builds run under Wine, and this OS's own builds natively.
void refuse_foreign_build(const content::InstallRecord& record) {
    if (!launch::launches_here(record.platform.os)) {
        throw std::runtime_error("app " + std::to_string(record.app_id) + " is a " +
                                 record.platform.os +
                                 " install, which does not launch on this system");
    }
}

// The option the player picked (`--option`), else the one Steam starts without asking.
std::optional<launch::LaunchOption> picked_option(const LaunchArguments& arguments,
                                                  const kv::Node& info,
                                                  const content::Platform& platform,
                                                  const launch::Owns& owns) {
    if (arguments.option.empty()) {
        return launch::choose_launch_option(info, platform, owns);
    }
    for (launch::LaunchOption& offered : launch::offered_launch_options(info, platform, owns)) {
        if (offered.key == arguments.option) {
            return std::move(offered);
        }
    }
    throw std::runtime_error("app " + std::to_string(arguments.app_id) + " has no launch option " +
                             arguments.option);
}

// The app's Workshop subscriptions as the game will read them. Items are not downloaded here, as
// that can take longer than a player waits for a game. A failure does not stop the launch.
void record_workshop(const Config& config, account::Session& session, std::uint32_t app_id) {
    try {
        const workshop::SubscribedItems subscribed =
            workshop::PublishedFiles(session).subscribed(app_id);
        const workshop::SyncReport report =
            workshop::ItemSync(session, workshop::ItemStore(config.data_dir(), app_id), app_id)
                .record(subscribed);
        const auto waiting =
            std::ranges::count_if(report.items, [](const workshop::StoredItem& item) {
                return item.state() == workshop::ItemState::Missing ||
                       item.state() == workshop::ItemState::Outdated;
            });
        if (!report.items.empty()) {
            lucent::info("launch", "app {}: {} Workshop items, {} to download (workshop sync)",
                         app_id, report.items.size(), waiting);
        }
    } catch (const std::exception& failure) {
        lucent::warn("launch", "app {}: Workshop items not read: {}", app_id, failure.what());
    }
}

// Syncs the cloud after the game of the build for `os` and tells Steam it ended; the sync's status.
int sync_after_exit(const Config& config, const LaunchArguments& arguments, const std::string& os,
                    LaunchSession& held) {
    CloudArguments after;
    after.app_id = arguments.app_id;
    after.os = os;
    after.request.upload = arguments.cloud.upload;
    after.exited = true;
    try {
        return sync_cloud(config, after, held.after_game(arguments.app_id));
    } catch (const std::runtime_error& failure) {
        // The game's own status stands, and the next launch tries the upload again.
        lucent::warn("launch", "app {}: exit cloud sync failed: {}", arguments.app_id,
                     failure.what());
        return 0;
    }
}

} // namespace

int launch_app(const Config& config, const LaunchArguments& arguments) {
    const content::Installs installs = installs_here(config);
    const content::InstallStore& store = installs.store();
    std::optional<content::InstallRecord> record = installs.load(arguments.app_id, arguments.os);
    // A game Steam installed runs from Steam's library when fumarole has no install of its own.
    std::optional<content::SteamInstall> steam_install;
    if (!record && !arguments.os.empty() && !installs.builds(arguments.app_id).empty()) {
        throw std::runtime_error("app " + std::to_string(arguments.app_id) + " has no " +
                                 arguments.os + " build installed by fumarole");
    }
    if (!record) {
        steam_install = installs.libraries().find(arguments.app_id);
        if (!steam_install || !steam_install->fully_installed()) {
            throw std::runtime_error("app " + std::to_string(arguments.app_id) +
                                     " is installed by neither fumarole nor Steam");
        }
    } else if (!record->complete) {
        throw std::runtime_error("app " + std::to_string(arguments.app_id) +
                                 " did not finish installing; run `fumarole install` again");
    }
    std::optional<launch::LaunchOption> option;
    std::vector<cloud::PendingOperation> pending;
    content::Redistributables redistributables;
    launch::WineLaunchRequest wine_request = arguments.request;
    std::optional<SteamMadeGame> steam_made;
    // The prefix's session may be starting beside this. One that is still being set up is waited
    // for before the cloud's files go into it, any other just before Wine is run.
    const launch::SessionGate gate(config.prefix_gate());
    if (gate.is_set() && !launch::WineLauncher(config).is_settled(wine_request)) {
        gate.wait();
    }
    LaunchSession held(config);
    {
        account::Session& session = held.session();
        // Steam takes most of a second for either, so both are asked at once.
        std::future<std::unique_ptr<account::Licences>> licences_asked =
            std::async(std::launch::async, [&session] {
                return std::make_unique<account::Licences>(session);
            });
        kv::Node info = account::ProductInfo(session.client()).app(arguments.app_id);
        const std::unique_ptr<account::Licences> licences = licences_asked.get();
        if (steam_install) {
            record = content::record_of(*steam_install, info);
            lucent::info("launch", "app {}: Steam's {} install at {}", arguments.app_id,
                         record->platform.os, record->path.string());
        }
        refuse_foreign_build(*record);
        wine_request.owned = licences->owns(arguments.app_id);
        if (!wine_request.owned) {
            lucent::warn("launch", "app {}: not among the account's licences", arguments.app_id);
        }
        if (std::vector<std::string> names = record->platform.os == "windows"
                                                 ? launch::steam_made_files(info, record->path)
                                                 : std::vector<std::string>();
            !names.empty()) {
            if (!wine_request.owned) {
                throw std::runtime_error(record->name + " is not owned by this account, so Steam " +
                                         "does not make its program");
            }
            steam_made.emplace(config, *record, std::move(names),
                               launch::WineLauncher(config).prefix_command(wine_request).prefix,
                               arguments.progress);
            if (!steam_made->made()) {
                if (!steam_made->agreed(arguments.make_program)) {
                    std::printf("%s\n", steam_made->consent_json().c_str());
                    lucent::error("launch",
                                  "app {}: Steam has to make this game's program for this device; "
                                  "launch again with --make-program to agree",
                                  arguments.app_id);
                    return kNeedsConsentStatus;
                }
                try {
                    steam_made->fetch(
                        content::Installer(session, installs, config.data_dir() / "apps"), info);
                } catch (const launch::ProgramNotMade& failure) {
                    steam_made->report_failure(failure.what());
                    throw;
                }
            }
        }
        option = picked_option(arguments, info, record->platform, [&licences](std::uint32_t app) {
            return licences->owns(app);
        });
        if (option) {
            launch::swap_program(*option, record->path,
                                 launch::program_swaps(config.program_swaps()));
        }
        redistributables = content::redistributables_of(info, *record, installs);
        for (std::uint32_t depot : redistributables.missing) {
            lucent::warn("launch",
                         "app {}: redistributable depot {} is not installed; run `fumarole install "
                         "{}` to fetch it",
                         arguments.app_id, depot, arguments.app_id);
        }
        // A SteamStub strong-mode game needs Valve's signed steamclient in its process. Provision
        // it (appid 1007) on demand and point the launcher's shell mode at it.
        if (option && launch::needs_signed_steamclient(
                          lucent::wine_prefix::path_under(record->path, option->executable))) {
            std::optional<std::filesystem::path> genuine = launch::genuine_steamclient_dir(store);
            if (!genuine) {
                lucent::info("launch",
                             "app {}: SteamStub game; installing Valve's signed steamclient "
                             "(appid {})",
                             arguments.app_id, launch::kSteamworksRedistAppId);
                content::Installer installer(session, installs, config.data_dir() / "apps");
                content::InstallRequest redist;
                redist.app_id = launch::kSteamworksRedistAppId;
                redist.platform.os = "windows";
                redist.for_fumarole = true;
                installer.install(redist);
                genuine = launch::genuine_steamclient_dir(store);
            }
            if (!genuine) {
                throw std::runtime_error("could not provision Valve's signed steamclient (appid " +
                                         std::to_string(launch::kSteamworksRedistAppId) +
                                         ") for the SteamStub game");
            }
            wine_request.genuine_steamclient_dir = genuine;
            lucent::info("launch", "app {}: SteamStub shell -- genuine steamclient at {}",
                         arguments.app_id, genuine->string());
        }
        // Beside the cloud sync, which it does not touch; the end of this block waits for it.
        const std::future<void> workshop = std::async(std::launch::async, [&] {
            record_workshop(config, session, arguments.app_id);
        });
        AppCloud cloud(config, session, arguments.app_id, info,
                       steam_install ? std::nullopt : record);
        pending = cloud.signal_launch_intent();
        // Steam offers to play anyway when the launch sync fails: a refused upload must not stop
        // every later launch (docs/issues/refused-cloud-upload-blocks-launch.md). The files here
        // stay as they are and the exit sync tries again.
        cloud::SyncReport report;
        try {
            report = cloud.sync(arguments.cloud, false);
        } catch (const std::runtime_error& failure) {
            lucent::warn("launch", "app {}: cloud sync failed, launching with the files here: {}",
                         arguments.app_id, failure.what());
        }
        if (!report.conflicts.empty()) {
            if (arguments.json) {
                std::printf("%s\n", conflicts_json(arguments.app_id, report).c_str());
            }
            lucent::error("launch",
                          "app {}: cloud conflicts; launch again with --keep local or --keep cloud",
                          arguments.app_id);
            return kConflictStatus;
        }
    }
    if (!option) {
        throw std::runtime_error("app " + std::to_string(arguments.app_id) +
                                 " has no launch option for " + record->platform.os + "/" +
                                 record->platform.arch);
    }
    lucent::info("launch", "app {}: launch option {} ({}): {} {}", arguments.app_id, option->key,
                 option->description, option->executable, option->arguments);
    int status = 0;
    const bool native = runs_natively(*record);
    if (native) {
        launch::NativeLaunchRequest request{arguments.request.log,
                                            arguments.request.extra_arguments};
        launch::NativeCommand command =
            launch::NativeLauncher(config).prepare(*record, *option, request);
        if (arguments.json) {
            print_launch_json({command.app_id,
                               record->platform.os,
                               command.executable,
                               command.working_dir,
                               {},
                               command.log,
                               command.program,
                               command.arguments,
                               command.environment,
                               {},
                               {}},
                              pending);
            return 0;
        }
        status = launch::NativeLauncher::run(command);
    } else {
        const launch::WineLauncher launcher(config);
        content::InstallRecord started = *record;
        try {
            gate.wait();
        } catch (const std::runtime_error&) {
            // Steam was told of the start, and is told of its end.
            sync_after_exit(config, arguments, steam_install ? "" : record->platform.os, held);
            throw;
        }
        if (steam_made) {
            try {
                started = steam_made->ready(launcher, wine_request,
                                            account::StoredSignIn(config.config_dir()).account());
            } catch (const launch::ProgramNotMade& failure) {
                steam_made->report_failure(failure.what());
                // Steam was told of the start, and is told of its end.
                sync_after_exit(config, arguments, steam_install ? "" : record->platform.os, held);
                throw;
            }
        }
        launch::WineCommand command =
            launcher.prepare(started, *option, wine_request, redistributables);
        if (arguments.json) {
            std::vector<std::string> stop_command{command.wine.string()};
            stop_command.insert(stop_command.end(), command.stop_arguments.begin(),
                                command.stop_arguments.end());
            print_launch_json({command.app_id, record->platform.os, command.executable,
                               command.working_dir, command.prefix, command.log,
                               command.wrapper.value_or(command.wine), command.arguments,
                               command.environment, command.token, stop_command},
                              pending);
            return 0;
        }
        status = launch::WineLauncher::run(command);
    }
    const int synced =
        sync_after_exit(config, arguments, steam_install ? "" : record->platform.os, held);
    return synced != 0 ? synced : status;
}

std::optional<LaunchArguments> parse_launch(int argc, char** argv) {
    if (argc < 3) {
        return std::nullopt;
    }
    LaunchArguments arguments;
    for (int i = 2; i < argc; ++i) {
        std::string_view flag(argv[i]);
        // The app id is the first word that is no option; options may stand on both its sides.
        if (arguments.app_id == 0 && !flag.starts_with('-')) {
            arguments.app_id = parse_app_id(argv[i]).value_or(0);
            if (arguments.app_id == 0) {
                return std::nullopt;
            }
        } else if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--progress") {
            arguments.progress = true;
        } else if (flag == "--make-program") {
            arguments.make_program = true;
        } else if (flag == "--os" && i + 1 < argc && is_os(argv[i + 1])) {
            arguments.os = argv[++i];
        } else if (flag == "--option" && i + 1 < argc) {
            arguments.option = argv[++i];
        } else if (flag == "--wine" && i + 1 < argc) {
            arguments.request.wine = std::filesystem::path(argv[++i]);
        } else if (flag == "--wrapper" && i + 1 < argc) {
            arguments.request.wrapper = std::filesystem::path(argv[++i]);
        } else if (flag == "--desktop" && i + 1 < argc && launch::is_desktop_spec(argv[i + 1])) {
            arguments.request.desktop = argv[++i];
        } else if (flag == "--no-cloud-upload") {
            arguments.cloud.upload = false;
        } else if (flag == "--keep" && i + 1 < argc) {
            arguments.cloud.keep = parse_keep(argv[++i]);
            if (!arguments.cloud.keep) {
                return std::nullopt;
            }
        } else if (flag == "--log" && i + 1 < argc) {
            arguments.request.log = std::filesystem::path(argv[++i]);
        } else if (flag == "--") {
            arguments.request.extra_arguments.assign(argv + i + 1, argv + argc);
            break;
        } else {
            return std::nullopt;
        }
    }
    return arguments.app_id == 0 ? std::nullopt : std::optional(arguments);
}

} // namespace fumarole::cli
