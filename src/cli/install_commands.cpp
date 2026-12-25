#include "cli/install_commands.h"

#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cli/arguments.h"
#include "cli/installs_here.h"
#include "cm/client.h"
#include "content/install_move.h"
#include "content/install_removal.h"
#include "content/installs.h"
#include "content/verifier.h"
#include "launch/made_programs.h"
#include "launch/native_launch.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::cli {

namespace {

constexpr double kMegabyte = 1024.0 * 1024.0;

// The Steam library an install is in, "" outside them.
std::string library_json(const content::Installs& installs, const std::filesystem::path& path) {
    return ",\"library\":" +
           lucent::text::json_quote(
               installs.libraries().holding(path).value_or(std::filesystem::path()).string());
}

// Where Steam stands on an install fumarole has just changed.
std::string steam_json(const content::Installs& installs, const std::filesystem::path& path,
                       content::SteamView view) {
    const bool shared =
        view == content::SteamView::Shared || view == content::SteamView::SharedAtNextStart;
    const bool waits =
        view == content::SteamView::SharedAtNextStart || view == content::SteamView::Held;
    return library_json(installs, path) + ",\"steam\":" + (shared ? "true" : "false") +
           ",\"steam_waits\":" + (waits ? "true" : "false");
}

void print_install_json(const content::Installs& installs, const content::InstallReport& report) {
    const content::InstallRecord& record = report.record;
    std::string out = "{\"event\":\"installed\",\"app_id\":" + std::to_string(record.app_id) +
                      ",\"name\":" + lucent::text::json_quote(record.name) +
                      ",\"path\":" + lucent::text::json_quote(record.path.string()) +
                      ",\"os\":" + lucent::text::json_quote(record.platform.os) +
                      ",\"build_id\":" + lucent::text::json_quote(record.build_id) +
                      steam_json(installs, record.path, report.steam) + ",\"depots\":[";
    for (size_t i = 0; i < record.depots.size(); ++i) {
        const content::InstalledDepot& depot = record.depots[i];
        out += (i == 0 ? "" : ",");
        out += "{\"depot_id\":" + std::to_string(depot.depot_id) + ",\"manifest_id\":\"" +
               std::to_string(depot.manifest_id) + "\",\"size\":" + std::to_string(depot.size) +
               "}";
    }
    out += "],\"files\":" + std::to_string(report.totals.files) +
           ",\"chunks_fetched\":" + std::to_string(report.totals.chunks_fetched) +
           ",\"chunks_present\":" + std::to_string(report.totals.chunks_present) +
           ",\"bytes_fetched\":" + std::to_string(report.totals.bytes_fetched) +
           ",\"bytes_written\":" + std::to_string(report.totals.bytes_written) +
           ",\"seconds\":" + std::to_string(report.seconds) + "}";
    std::printf("%s\n", out.c_str());
}

// One line a second.
void print_progress(const content::InstallProgress& progress) {
    std::printf("{\"event\":\"progress\",\"app_id\":%u,\"bytes_done\":%llu,"
                "\"bytes_total\":%llu,\"bytes_per_second\":%.0f}\n",
                progress.app_id, static_cast<unsigned long long>(progress.bytes_done),
                static_cast<unsigned long long>(progress.bytes_total), progress.bytes_per_second);
    std::fflush(stdout);
}

[[noreturn]] void throw_not_installed(std::uint32_t app_id, const std::string& os) {
    throw std::runtime_error("app " + std::to_string(app_id) + " has no " +
                             (os.empty() ? "" : os + " ") + "build installed by fumarole or Steam");
}

} // namespace

// `installed`: every build fumarole recorded, as it is now, from this machine alone (no network, no
// account).
int installed(const Config& config, bool json) {
    const content::Installs installs = installs_here(config);
    std::string out = "[";
    for (const content::InstallRecord& record : installs.all()) {
        const char* state = record.complete ? "installed" : "installing";
        if (!json) {
            std::printf("%u\t%s\t%s\t%s\n", record.app_id, record.platform.os.c_str(), state,
                        record.path.string().c_str());
            continue;
        }
        out += (out.size() == 1 ? "" : ",");
        out += "{\"app_id\":" + std::to_string(record.app_id) +
               ",\"name\":" + lucent::text::json_quote(record.name) +
               ",\"os\":" + lucent::text::json_quote(record.platform.os) +
               ",\"path\":" + lucent::text::json_quote(record.path.string()) + ",\"state\":\"" +
               state + "\",\"build_id\":" + lucent::text::json_quote(record.build_id) +
               ",\"launchable\":" + (launch::launches_here(record.platform.os) ? "true" : "false") +
               library_json(installs, record.path) +
               ",\"steam\":" + (record.complete && record.in_steam() ? "true" : "false") + "}";
    }
    if (json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

int install(const Config& config, const InstallArguments& arguments) {
    const content::Installs installs = installs_here(config);
    content::InstallRequest request = arguments.request;
    request.nearby = config.nearby();
    // Before the sign-in: a wrong folder is refused at once.
    if (request.library) {
        request.library = installs.libraries().resolve(*request.library);
    } else if (request.into) {
        request.library = installs.libraries().known(*request.into);
        if (!request.library && !std::filesystem::is_directory(*request.into)) {
            throw std::runtime_error(request.into->string() + " is not a folder");
        }
    }
    if (const std::optional<content::InstallRecord> record =
            installs.load(request.app_id, request.platform.os)) {
        installs.libraries().check_idle(record->app_id, record->path);
    }
    if (arguments.json) {
        request.progress = print_progress;
    }
    const account::StoredSignIn sign_in(config.config_dir());
    cm::Client client;
    account::Session session(client, sign_in);
    content::Installer installer(session, installs, config.data_dir() / "apps");
    content::InstallReport report = installer.install(request);
    double seconds = std::max(report.seconds, 0.001);
    lucent::info(
        "install",
        "app {} installed: {} files, {} chunks fetched ({:.1f} MiB, {:.1f} of them from a nearby "
        "copy), {} already present, "
        "{:.1f} MiB written in {:.1f} s ({:.1f} MiB/s fetched)",
        report.record.app_id, report.totals.files, report.totals.chunks_fetched,
        static_cast<double>(report.totals.bytes_fetched) / kMegabyte,
        static_cast<double>(report.totals.bytes_nearby) / kMegabyte, report.totals.chunks_present,
        static_cast<double>(report.totals.bytes_written) / kMegabyte, seconds,
        static_cast<double>(report.totals.bytes_fetched) / kMegabyte / seconds);
    if (arguments.json) {
        print_install_json(installs, report);
    }
    return 0;
}

// `update`: brings an installed build, fumarole's or the desktop Steam client's (the `--os` one,
// else the preferred), up to the public branch where it is, fetching only what changed.
int update(const Config& config, const BuildArguments& arguments) {
    const content::Installs installs = installs_here(config);
    const std::optional<content::InstallRecord> record =
        installs.load(arguments.app_id, arguments.os);
    const std::optional<content::SteamInstall> steam =
        record ? std::nullopt : installs.libraries().find(arguments.app_id);
    if (!record && !steam) {
        throw_not_installed(arguments.app_id, arguments.os);
    }
    // Before the sign-in: Steam may have the install in memory.
    installs.libraries().check_idle(arguments.app_id, record ? record->path : steam->path);
    InstallArguments install_arguments;
    install_arguments.json = arguments.json;
    install_arguments.request.app_id = arguments.app_id;
    install_arguments.request.platform.os = record ? record->platform.os : arguments.os;
    install_arguments.request.only_installed = true;
    return install(config, install_arguments);
}

int verify(const Config& config, const BuildArguments& arguments) {
    const std::uint32_t app_id = arguments.app_id;
    const content::Installs installs = installs_here(config);
    const std::optional<content::InstallRecord> record =
        find_install(config, installs, app_id, arguments.os, {.manifests = true});
    if (!record) {
        throw_not_installed(app_id, arguments.os);
    }
    content::VerifyReport report = content::Verifier(installs.store()).verify(*record);
    for (const std::string& path : report.missing) {
        lucent::warn("verify", "missing: {}", path);
    }
    for (const std::string& path : report.wrong) {
        lucent::warn("verify", "wrong size or hash: {}", path);
    }
    lucent::info("verify",
                 "app {}: {} files, {:.1f} MiB checked in {:.1f} s; {} missing, {} wrong{}", app_id,
                 report.files, static_cast<double>(report.bytes) / kMegabyte, report.seconds,
                 report.missing.size(), report.wrong.size(),
                 record->complete ? "" : " (install incomplete)");
    if (arguments.json) {
        std::printf("{\"app_id\":%u,\"ok\":%s,\"complete\":%s,\"files\":%zu,\"bytes\":%llu,"
                    "\"missing\":%zu,\"wrong\":%zu}\n",
                    app_id, report.ok() ? "true" : "false", record->complete ? "true" : "false",
                    report.files, static_cast<unsigned long long>(report.bytes),
                    report.missing.size(), report.wrong.size());
    }
    return report.ok() && record->complete ? 0 : 1;
}

// Brings an install's files back to its manifests: the in-place install re-reads every chunk and
// fetches only those missing or wrong (bringing a build that is behind to the current one, as
// Steam's own repair does), then the files are verified.
int repair(const Config& config, const BuildArguments& arguments) {
    BuildArguments quiet = arguments;
    quiet.json = false;
    update(config, quiet);
    return verify(config, arguments);
}

// `move`: the build into another Steam library, fumarole's or the Steam client's.
int move(const Config& config, const MoveArguments& arguments) {
    const content::Installs installs = installs_here(config);
    const std::filesystem::path library = installs.libraries().resolve(arguments.library);
    std::optional<content::InstallRecord> record =
        find_install(config, installs, arguments.build.app_id, arguments.build.os,
                     {.steam_facts = true, .manifests = true});
    if (!record) {
        throw_not_installed(arguments.build.app_id, arguments.build.os);
    }
    const content::InstallMove move(installs, arguments.build.json
                                                  ? content::ReportProgress(print_progress)
                                                  : content::ReportProgress());
    const content::MoveReport report = move.to_library(std::move(*record), library);
    if (arguments.build.json) {
        std::printf("{\"event\":\"moved\",\"app_id\":%u,\"name\":%s,\"path\":%s,\"os\":%s%s,"
                    "\"bytes_copied\":%llu,\"seconds\":%f}\n",
                    report.record.app_id, lucent::text::json_quote(report.record.name).c_str(),
                    lucent::text::json_quote(report.record.path.string()).c_str(),
                    lucent::text::json_quote(report.record.platform.os).c_str(),
                    steam_json(installs, report.record.path, report.steam).c_str(),
                    static_cast<unsigned long long>(report.bytes_copied), report.seconds);
    }
    return 0;
}

// `libraries`: the Steam libraries on this machine, the one new installs go to marked.
int libraries(const Config& config, const LibrariesArguments& arguments) {
    const content::Installs installs = installs_here(config);
    const content::SteamLibraries& known = installs.libraries();
    if (arguments.choose) {
        known.choose_default(*arguments.choose);
    }
    const std::filesystem::path chosen = known.default_library().value_or(std::filesystem::path());
    std::string out = "[";
    for (const std::filesystem::path& library : known.all()) {
        const std::uintmax_t free = std::filesystem::space(library).available;
        if (!arguments.json) {
            std::printf("%s\t%s\t%llu\n", library.string().c_str(),
                        library == chosen ? "default" : "", static_cast<unsigned long long>(free));
            continue;
        }
        out += (out.size() == 1 ? "" : ",");
        out += "{\"path\":" + lucent::text::json_quote(library.string()) +
               ",\"default\":" + (library == chosen ? "true" : "false") +
               ",\"bytes_free\":" + std::to_string(free) + "}";
    }
    if (arguments.json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

// `uninstall`: fumarole's builds (the `--os` one, else all of them), else the Steam client's.
int uninstall(const Config& config, const BuildArguments& arguments) {
    const content::Installs installs = installs_here(config);
    const std::size_t gone = installs.forget_gone(arguments.app_id, arguments.os);
    std::vector<std::string> systems;
    for (const content::InstallRecord& record : installs.builds(arguments.app_id)) {
        if (arguments.os.empty() || record.platform.os == arguments.os) {
            systems.push_back(record.platform.os);
        }
    }
    if (systems.empty() && gone > 0) {
        lucent::info("uninstall", "app {}: Steam had already uninstalled it", arguments.app_id);
        return 0;
    }
    if (systems.empty()) {
        systems.push_back(arguments.os);
    }
    for (const std::string& os : systems) {
        std::optional<content::InstallRecord> record =
            find_install(config, installs, arguments.app_id, os, {.manifests = true});
        if (!record) {
            throw_not_installed(arguments.app_id, os);
        }
        if (record->platform.os == "windows") {
            launch::MadePrograms::forget(config.data_dir(), record->app_id);
        }
        content::uninstall(installs, std::move(*record));
    }
    return 0;
}

std::optional<InstallArguments> parse_install(int argc, char** argv) {
    if (argc < 3) {
        return std::nullopt;
    }
    InstallArguments arguments;
    std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
    if (!app_id) {
        return std::nullopt;
    }
    arguments.request.app_id = *app_id;
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--os" && i + 1 < argc && is_os(argv[i + 1])) {
            arguments.request.platform.os = argv[++i];
        } else if (flag == "--path" && i + 1 < argc && !arguments.request.placed()) {
            arguments.request.path = std::filesystem::path(argv[++i]);
        } else if (flag == "--library" && i + 1 < argc && !arguments.request.placed()) {
            arguments.request.library = std::filesystem::path(argv[++i]);
        } else if (flag == "--into" && i + 1 < argc && !arguments.request.placed()) {
            arguments.request.into = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

// `<appid> [--os OS] [--json]`, the json flag only where `json_allowed`.
std::optional<BuildArguments> parse_build(int argc, char** argv, bool json_allowed) {
    if (argc < 3) {
        return std::nullopt;
    }
    BuildArguments arguments;
    std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
    if (!app_id) {
        return std::nullopt;
    }
    arguments.app_id = *app_id;
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--json" && json_allowed) {
            arguments.json = true;
        } else if (flag == "--os" && i + 1 < argc && is_os(argv[i + 1])) {
            arguments.os = argv[++i];
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

std::optional<MoveArguments> parse_move(int argc, char** argv) {
    MoveArguments arguments;
    // The rest is a build's.
    std::vector<char*> build;
    for (int i = 0; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--library" && i + 1 < argc) {
            arguments.library = argv[++i];
        } else {
            build.push_back(argv[i]);
        }
    }
    const std::optional<BuildArguments> parsed =
        parse_build(static_cast<int>(build.size()), build.data(), true);
    if (!parsed || arguments.library.empty()) {
        return std::nullopt;
    }
    arguments.build = *parsed;
    return arguments;
}

std::optional<LibrariesArguments> parse_libraries(int argc, char** argv) {
    LibrariesArguments arguments;
    for (int i = 2; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--default" && i + 1 < argc) {
            arguments.choose = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

} // namespace fumarole::cli
