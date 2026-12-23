#include "cli/install_commands.h"

#include "account/product_info.h"
#include "account/session.h"
#include "account/token_store.h"
#include "cli/arguments.h"
#include "cli/signed_in_account.h"
#include "cm/client.h"
#include "content/install_removal.h"
#include "content/steam_installs.h"
#include "content/updates.h"
#include "content/verifier.h"
#include "launch/native_launch.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace fumarole::cli {

namespace {

constexpr double kMegabyte = 1024.0 * 1024.0;

void print_install_json(const content::InstallReport& report) {
    const content::InstallRecord& record = report.record;
    std::string out = "{\"event\":\"installed\",\"app_id\":" + std::to_string(record.app_id) +
                      ",\"name\":" + lucent::text::json_quote(record.name) +
                      ",\"path\":" + lucent::text::json_quote(record.path.string()) +
                      ",\"os\":" + lucent::text::json_quote(record.platform.os) +
                      ",\"build_id\":" + lucent::text::json_quote(record.build_id) +
                      ",\"depots\":[";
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

// Whether two install folders are the same, however each is spelt.
bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code error;
    return std::filesystem::weakly_canonical(a, error) ==
           std::filesystem::weakly_canonical(b, error);
}

} // namespace

// `installed`: every build fumarole recorded, from the store alone (no network, no account).
int installed(const Config& config, bool json) {
    std::string out = "[";
    for (const content::InstallRecord& record : content::InstallStore(config.data_dir()).all()) {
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
               "}";
    }
    if (json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

int install(const Config& config, const InstallArguments& arguments) {
    account::TokenStore tokens(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(tokens));
    content::InstallStore store(config.data_dir());
    content::Installer installer(session, store, config.data_dir() / "apps");
    content::InstallRequest request = arguments.request;
    if (arguments.json) {
        // One line a second while depots download, before the final "installed" line.
        request.progress = [](const content::InstallProgress& progress) {
            std::printf("{\"event\":\"progress\",\"app_id\":%u,\"bytes_done\":%llu,"
                        "\"bytes_total\":%llu,\"bytes_per_second\":%.0f}\n",
                        progress.app_id, static_cast<unsigned long long>(progress.bytes_done),
                        static_cast<unsigned long long>(progress.bytes_total),
                        progress.bytes_per_second);
            std::fflush(stdout);
        };
    }
    content::InstallReport report = installer.install(request);
    double seconds = std::max(report.seconds, 0.001);
    lucent::info("install",
                 "app {} installed: {} files, {} chunks fetched ({:.1f} MiB), {} already present, "
                 "{:.1f} MiB written in {:.1f} s ({:.1f} MiB/s fetched)",
                 report.record.app_id, report.totals.files, report.totals.chunks_fetched,
                 static_cast<double>(report.totals.bytes_fetched) / kMegabyte,
                 report.totals.chunks_present,
                 static_cast<double>(report.totals.bytes_written) / kMegabyte, seconds,
                 static_cast<double>(report.totals.bytes_fetched) / kMegabyte / seconds);
    if (arguments.json) {
        print_install_json(report);
    }
    return 0;
}

// `updates`: each install, fumarole's and the desktop Steam client's, checked against the public
// branch on Steam's servers. A Steam install fumarole has updated is fumarole's record.
int updates(const Config& config, bool json) {
    struct Checked {
        content::InstallRecord record;
        const char* source;
    };
    std::vector<Checked> checked;
    for (content::InstallRecord& record : content::InstallStore(config.data_dir()).all()) {
        if (record.complete) {
            checked.push_back({std::move(record), "fumarole"});
        }
    }
    std::vector<content::SteamInstall> steam = content::steam_installs(config.steam_roots());
    std::erase_if(steam, [&checked](const content::SteamInstall& install) {
        return std::ranges::any_of(checked, [&install](const Checked& known) {
            return known.record.app_id == install.app_id &&
                   same_folder(known.record.path, install.path);
        });
    });
    std::vector<std::uint32_t> ids;
    for (const Checked& known : checked) {
        ids.push_back(known.record.app_id);
    }
    for (const content::SteamInstall& install : steam) {
        ids.push_back(install.app_id);
    }
    std::ranges::sort(ids);
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    // Nothing installed is nothing to ask Steam about, so no logon.
    if (ids.empty()) {
        if (json) {
            std::printf("[]\n");
        }
        return 0;
    }
    account::TokenStore tokens(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(tokens));
    const std::map<std::uint32_t, kv::Node> infos =
        account::ProductInfo(session.client()).apps(ids);
    for (const content::SteamInstall& install : steam) {
        const auto info = infos.find(install.app_id);
        if (info != infos.end()) {
            checked.push_back({content::record_of(install, info->second), "steam"});
        }
    }
    std::string out = "[";
    for (const Checked& known : checked) {
        const content::InstallRecord& record = known.record;
        const auto info = infos.find(record.app_id);
        if (info == infos.end()) {
            continue;
        }
        const std::string latest = content::latest_build(info->second);
        const bool behind = content::behind(record.depots, info->second);
        if (!json) {
            std::printf("%u\t%s\t%s\t%s\t%s\t%s\n", record.app_id, record.platform.os.c_str(),
                        known.source, behind ? "update" : "current", latest.c_str(),
                        record.path.string().c_str());
            continue;
        }
        out += (out.size() == 1 ? "" : ",");
        out += "{\"app_id\":" + std::to_string(record.app_id) +
               ",\"name\":" + lucent::text::json_quote(record.name) +
               ",\"os\":" + lucent::text::json_quote(record.platform.os) +
               ",\"path\":" + lucent::text::json_quote(record.path.string()) + ",\"source\":\"" +
               known.source + "\",\"build_id\":" + lucent::text::json_quote(record.build_id) +
               ",\"latest_build_id\":" + lucent::text::json_quote(latest) +
               ",\"update\":" + (behind ? "true" : "false") + "}";
    }
    if (json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

// `update`: brings an installed build up to the public branch where it is, fumarole's install of it
// (the `--os` build, else the preferred one) or else the desktop Steam client's, fetching only what
// changed. A Steam client's install is fumarole's record from then on.
int update(const Config& config, const BuildArguments& arguments) {
    InstallArguments install_arguments;
    install_arguments.json = arguments.json;
    content::InstallRequest& request = install_arguments.request;
    request.app_id = arguments.app_id;
    if (std::optional<content::InstallRecord> record =
            content::InstallStore(config.data_dir()).load(arguments.app_id, arguments.os)) {
        request.platform.os = record->platform.os;
        request.path = record->path;
    } else if (std::optional<content::SteamInstall> steam =
                   content::find_steam_install(arguments.app_id, config.steam_roots())) {
        account::TokenStore tokens(config.config_dir());
        cm::Client client;
        account::Session session(client, stored_or_throw(tokens));
        const kv::Node info = account::ProductInfo(session.client()).app(arguments.app_id);
        request.platform.os = content::record_of(*steam, info).platform.os;
        request.path = steam->path;
    } else {
        throw std::runtime_error("app " + std::to_string(arguments.app_id) + " is not installed");
    }
    return install(config, install_arguments);
}

int verify(const Config& config, const BuildArguments& arguments) {
    const std::uint32_t app_id = arguments.app_id;
    const bool json = arguments.json;
    content::InstallStore store(config.data_dir());
    std::optional<content::InstallRecord> record = store.load(app_id, arguments.os);
    if (!record) {
        // The Steam client's install, checked against the manifests of the depots it records.
        std::optional<content::SteamInstall> steam =
            content::find_steam_install(app_id, config.steam_roots());
        if (!steam) {
            throw std::runtime_error("app " + std::to_string(app_id) + " has no " +
                                     (arguments.os.empty() ? "" : arguments.os + " ") +
                                     "build installed by fumarole or Steam");
        }
        account::TokenStore tokens(config.config_dir());
        cm::Client client;
        account::Session session(client, stored_or_throw(tokens));
        const kv::Node info = account::ProductInfo(session.client()).app(app_id);
        record = content::record_of(*steam, info);
        content::Installer(session, store, config.data_dir() / "apps")
            .store_manifests(*record, info);
    }
    content::VerifyReport report = content::Verifier(store).verify(*record);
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
    if (json) {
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

int uninstall(const Config& config, const BuildArguments& arguments) {
    content::uninstall(content::InstallStore(config.data_dir()), arguments.app_id, arguments.os);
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
        } else if (flag == "--path" && i + 1 < argc) {
            arguments.request.path = std::filesystem::path(argv[++i]);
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

} // namespace fumarole::cli
