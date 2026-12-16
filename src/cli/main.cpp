// `fumarole`: the CLI's entry point, which reads the command and hands it to its owner.
#include "cli/account_commands.h"
#include "cli/arguments.h"
#include "cli/cloud_command.h"
#include "cli/install_commands.h"
#include "cli/launch_command.h"
#include "cli/prefix_command.h"
#include "config/config.h"
#ifdef __APPLE__
#include "launch/native_launch.h"
#endif

#include <lucent/log.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::cli {

namespace {

int usage(std::FILE* out = stderr) {
    std::fprintf(
        out,
        "usage: fumarole auth [--from-steam | --qr PNG | --export | --import | --status] | list "
        "[--json] | installed [--json] | "
        "web-session | ticket <appid> | stats <appid>\n"
        "       fumarole cloud <appid> [--no-cloud-upload] [--keep local|cloud] [--exited] "
        "[--json] | --backup DIR\n"
        "       fumarole install <appid> [--os windows|macos|linux] [--path DIR] "
        "[--json]\n"
        "       fumarole updates [--json] | update <appid> [--os OS] [--json]\n"
        "       fumarole verify <appid> [--os OS] [--json] | repair <appid> [--os OS] [--json]\n"
        "       fumarole uninstall <appid> [--os OS]\n"
        "       fumarole launch <appid> [--os OS] [--wine WINE] [--wrapper PROGRAM] [--log FILE] "
        "[--json] "
        "[--no-cloud-upload] "
        "[--keep local|cloud] [-- game arguments]\n"
        "       fumarole prefix start|stop <appid> [--os windows] [--wine WINE] [--wrapper "
        "PROGRAM]\n"
        "       fumarole steam-host --steam-dir DIR -- GAME [arguments]   (macOS; run by "
        "launch)\n"
        "\n"
        "auth --export prints the stored account (else the desktop Steam client's saved login) "
        "as one\n"
        "JSON line on stdout, a secret; auth --import reads that line on stdin, logs on with it "
        "and\n"
        "stores it. Both exit non-zero with a message on stderr when there is no account.\n"
        "auth --status prints the stored account's name and exits 0, offline; with none it exits "
        "1.\n"
        "Each OS's build of a game is its own install. Without --os, uninstall removes every "
        "build;\n"
        "the others take the host's OS build, else Windows, else the one installed.\n");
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
    if (command == "launch") {
        std::optional<LaunchArguments> arguments = parse_launch(argc, argv);
        return arguments ? launch_app(config, *arguments) : usage();
    }
    if (command == "prefix") {
        std::optional<PrefixArguments> arguments = parse_prefix(argc, argv);
        return arguments ? prefix(config, *arguments) : usage();
    }
#ifdef __APPLE__
    if (command == "steam-host" && argc >= 6 && std::string_view(argv[2]) == "--steam-dir" &&
        std::string_view(argv[4]) == "--") {
        return launch::run_steam_host(argv[3], std::vector<std::string>(argv + 5, argv + argc));
    }
#endif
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
        return fumarole::cli::run(argc, argv);
    } catch (const std::exception& failure) {
        lucent::error("fumarole", "{}", failure.what());
        return 1;
    }
}
