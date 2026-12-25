// `fumarole`: the CLI's entry point, which reads the command and hands it to its owner.
#include "account/logon_refusal.h"
#include "cli/account_commands.h"
#include "cli/arguments.h"
#include "cli/cloud_command.h"
#include "cli/friends_command.h"
#include "cli/install_commands.h"
#include "cli/launch_command.h"
#include "cli/library_command.h"
#include "cli/prefix_command.h"
#include "cli/workshop_command.h"
#include "config/config.h"
#include "content/steam_libraries.h"
#include "launch/program_not_made.h"
#include "launch/steam_host.h"
#include "platform/diagnostics.h"

#include <lucent/log.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::cli {

// Exit status when Steam refuses the stored sign-in for now: sysexits' "try again later", which a
// launched game's own status is unlikely to be.
constexpr int kSignInsRefusedStatus = 75;
// Exit status when a running Steam client has the install in memory, so nothing was changed:
// sysexits' "unavailable".
constexpr int kSteamRunningStatus = 69;
// Exit status when Steam did not make the game's program: sysexits' "protocol error".
constexpr int kProgramNotMadeStatus = 76;
// Exit status when only signing in again helps: sysexits' "no permission".
constexpr int kSignInEndedStatus = 77;

namespace {

int usage(std::FILE* out = stderr) {
    std::fprintf(
        out,
        "usage: fumarole auth [--from-steam | --qr PNG | --export | --import | --status] | list "
        "[--json] | installed [--json] | "
        "web-session | ticket <appid> | stats <appid>\n"
        "       fumarole cloud <appid> [--no-cloud-upload] [--keep local|cloud] [--exited] "
        "[--json] | --backup DIR\n"
        "       fumarole install <appid> [--os windows|macos|linux] [--library DIR | "
        "--into DIR | --path DIR] [--json]\n"
        "       fumarole move <appid> [--os OS] --library DIR [--json] | libraries [--default DIR] "
        "[--json]\n"
        "       fumarole library --json\n"
        "       fumarole updates [--json] | update <appid> [--os OS] [--json]\n"
        "       fumarole verify <appid> [--os OS] [--json] | repair <appid> [--os OS] [--json]\n"
        "       fumarole uninstall <appid> [--os OS]\n"
        "       fumarole launch <appid> [--os OS] [--option KEY] [--wine WINE] [--wrapper PROGRAM] "
        "[--desktop NAME,WIDTHxHEIGHT] [--log FILE] "
        "[--json] [--progress] [--make-program] "
        "[--no-cloud-upload] "
        "[--keep local|cloud] [-- game arguments]\n"
        "       fumarole workshop list|installed|sync <appid> | search <appid> [--text TEXT] "
        "[--tag TAG]... [--sort ORDER] [--page N] [--count N] | item <id>... | "
        "subscribe|unsubscribe|enable|disable <appid> <id>... | session\n"
        "       fumarole friends session [--as online|away|invisible]\n"
        "       fumarole prefix start|stop <appid> [--os windows] [--wine WINE] [--wrapper "
        "PROGRAM]\n"
        "       fumarole steam-host --steam-dir DIR [--home DIR] -- GAME [arguments]   (macOS, "
        "Linux; run by launch)\n"
        "\n"
        "auth --export prints the stored account (else the desktop Steam client's saved login) "
        "as one\n"
        "JSON line on stdout, a secret; auth --import reads that line on stdin, logs on with it "
        "and\n"
        "stores it. Both exit non-zero with a message on stderr when there is no account.\n"
        "library --json prints what list and updates do, from one sign-in: "
        "{\"owned\":[...],\"updates\":[...]}.\n"
        "workshop prints JSON lines; workshop session reads commands, each a JSON array of words, "
        "on stdin\nand answers them from one sign-in (docs/workshop.md).\n"
        "friends session does the same for the friends list and messages (docs/friends.md).\n"
        "auth --status prints the stored account's name and exits 0, offline; with none it exits "
        "1.\n"
        "Each OS's build of a game is its own install. Without --os, uninstall removes every "
        "build\nfumarole has; the others take the host's OS build, else Windows, else the one "
        "installed.\n"
        "install puts a new game in a Steam library: --library's, else the one libraries --default "
        "chose,\nelse Steam's own. A build Steam would keep there is Steam's install too.\n"
        "--into takes a Steam library as --library does, and any other folder to keep games in.\n"
        "launch --json prepares the launch and prints the command instead of running it. It is no "
        "dry "
        "run:\nit updates the prefix and syncs the cloud as launch does.\n"
        "Exit status 69: Steam is running and has the install in memory; close it and try "
        "again.\n"
        "Exit status 78: Steam has to make this game's program for this device; launch it again "
        "with\n--make-program to agree (docs/launch.md). 76: Steam did not make it.\n"
        "Exit status 75: Steam refuses the stored sign-in for now; try again later. 77: it ran out "
        "or "
        "has been\n"
        "refused for a day; sign in again.\n");
    return out == stderr ? 2 : 0;
}

int run(int argc, char** argv) {
    if (argc < 2) {
        return usage();
    }
    const std::string_view first(argv[1]);
    if (first == "--help" || first == "-h" || first == "help") {
        return usage(stdout);
    }
    Config config = Config::from_environment();
    std::string command = argv[1];
    if (command == "auth") {
        if (argc == 2) {
            return auth(config, false, std::nullopt);
        }
        if (argc == 3 && std::string_view(argv[2]) == "--from-steam") {
            return auth(config, true, std::nullopt);
        }
        if (argc == 3 && std::string_view(argv[2]) == "--export") {
            return export_account(config);
        }
        if (argc == 3 && std::string_view(argv[2]) == "--import") {
            return import_account(config);
        }
        if (argc == 3 && std::string_view(argv[2]) == "--status") {
            return account_status(config);
        }
        if (argc == 4 && std::string_view(argv[2]) == "--qr") {
            return auth(config, false, std::filesystem::path(argv[3]));
        }
        return usage();
    }
    if (command == "list" && (argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--json"))) {
        return list(config, argc == 3);
    }
    if (command == "library" && argc == 3 && std::string_view(argv[2]) == "--json") {
        return library(config);
    }
    if (command == "installed" &&
        (argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--json"))) {
        return installed(config, argc == 3);
    }
    if (command == "web-session" && argc == 2) {
        return web_session(config);
    }
    if (command == "ticket" && argc == 3) {
        std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
        return app_id ? ticket(config, *app_id) : usage();
    }
    if (command == "stats" && argc == 3) {
        std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
        return app_id ? stats(config, *app_id) : usage();
    }
    if (command == "cloud") {
        std::optional<CloudArguments> arguments = parse_cloud(argc, argv);
        return arguments ? cloud_files(config, *arguments) : usage();
    }
    if (command == "install") {
        std::optional<InstallArguments> arguments = parse_install(argc, argv);
        return arguments ? install(config, *arguments) : usage();
    }
    if (command == "move") {
        std::optional<MoveArguments> arguments = parse_move(argc, argv);
        return arguments ? move(config, *arguments) : usage();
    }
    if (command == "libraries") {
        std::optional<LibrariesArguments> arguments = parse_libraries(argc, argv);
        return arguments ? libraries(config, *arguments) : usage();
    }
    if (command == "launch") {
        std::optional<LaunchArguments> arguments = parse_launch(argc, argv);
        return arguments ? launch_app(config, *arguments) : usage();
    }
    if (command == "prefix") {
        std::optional<PrefixArguments> arguments = parse_prefix(argc, argv);
        return arguments ? prefix(config, *arguments) : usage();
    }
    if (command == "workshop") {
        const std::optional<int> status =
            workshop(config, std::vector<std::string>(argv + 2, argv + argc));
        return status ? *status : usage();
    }
    if (command == "friends") {
        const std::optional<int> status =
            friends(config, std::vector<std::string>(argv + 2, argv + argc));
        return status ? *status : usage();
    }
    if (command == "steam-host") {
        launch::SteamHostRequest request;
        if (!launch::parse_steam_host(std::vector<std::string>(argv + 2, argv + argc), request)) {
            return usage();
        }
        request.user_home = config.home_dir();
        return launch::run_steam_host(request);
    }
    if (command == "uninstall") {
        std::optional<BuildArguments> arguments = parse_build(argc, argv, false);
        if (!arguments) {
            return usage();
        }
        return uninstall(config, *arguments);
    }
    if (command == "updates" &&
        (argc == 2 || (argc == 3 && std::string_view(argv[2]) == "--json"))) {
        return updates(config, argc == 3);
    }
    if (command == "update") {
        std::optional<BuildArguments> arguments = parse_build(argc, argv, true);
        return arguments ? update(config, *arguments) : usage();
    }
    if (command == "verify") {
        std::optional<BuildArguments> arguments = parse_build(argc, argv, true);
        return arguments ? verify(config, *arguments) : usage();
    }
    if (command == "repair") {
        std::optional<BuildArguments> arguments = parse_build(argc, argv, true);
        return arguments ? repair(config, *arguments) : usage();
    }
    return usage();
}

} // namespace

} // namespace fumarole::cli

int main(int argc, char** argv) {
    try {
        fumarole::platform::log_to_stderr();
        return fumarole::cli::run(argc, argv);
    } catch (const fumarole::account::SignInsRefused& refused) {
        lucent::error("fumarole", "{}", refused.what());
        return fumarole::cli::kSignInsRefusedStatus;
    } catch (const fumarole::account::SignInEnded& ended) {
        lucent::error("fumarole", "{}", ended.what());
        return fumarole::cli::kSignInEndedStatus;
    } catch (const fumarole::launch::ProgramNotMade& failure) {
        lucent::error("fumarole", "the game's program was not made: {}", failure.what());
        return fumarole::cli::kProgramNotMadeStatus;
    } catch (const fumarole::content::SteamRunning& running) {
        lucent::error("fumarole", "{}", running.what());
        return fumarole::cli::kSteamRunningStatus;
    } catch (const std::exception& failure) {
        lucent::error("fumarole", "{}", failure.what());
        return 1;
    }
}
