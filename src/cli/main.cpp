#include "account/licences.h"
#include "account/product_info.h"
#include "account/qr_sign_in.h"
#include "account/session.h"
#include "account/steam_login.h"
#include "account/tickets.h"
#include "account/token_store.h"
#include "account/web_login.h"
#include "cli/app_cloud.h"
#include "cloud/cloud_backup.h"
#include "cm/client.h"
#include "config/config.h"
#include "content/install_removal.h"
#include "content/installer.h"
#include "content/redistributables.h"
#include "content/steam_installs.h"
#include "content/updates.h"
#include "content/verifier.h"
#include "launch/launch_option.h"
#include "launch/prefix_session.h"
#include "launch/steamstub_shell.h"
#include "launch/wine_launch.h"
#ifdef __APPLE__
#include "launch/native_launch.h"
#endif
#include "stats/user_stats.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::cli {

namespace {

// Exit status when cloud conflicts stopped a sync or a launch.
constexpr int kConflictStatus = 3;

account::StoredAccount stored_or_throw(const account::TokenStore& store) {
    auto account = store.load();
    if (!account) {
        throw std::runtime_error("not signed in; run `fumarole auth` first");
    }
    return *account;
}

account::StoredAccount sign_in_from_steam(const Config& config) {
    account::SteamLogin sign_in(config.steam_roots());
    return sign_in.run();
}

account::StoredAccount sign_in_by_qr(const std::filesystem::path& qr) {
    account::QrSignIn sign_in(qr);
    return sign_in.run(std::chrono::minutes(90));
}

// Logs `signed_in` on, which checks its token and gives its steam id, then stores it.
int keep_signed_in(const Config& config, account::StoredAccount signed_in) {
    account::TokenStore store(config.config_dir());
    {
        cm::Client client;
        account::Session session(client, signed_in);
        signed_in.steam_id = session.steam_id();
    }
    store.save(signed_in);
    lucent::info("auth", "refresh token stored in {}", store.path().string());
    return 0;
}

int auth(const Config& config, bool from_steam, const std::optional<std::filesystem::path>& qr) {
    return keep_signed_in(
        config, from_steam ? sign_in_from_steam(config)
                           : sign_in_by_qr(qr.value_or(config.scratch_dir() / "auth" / "qr.png")));
}

// Prints the stored account, else the desktop client's saved login, as one JSON line: a secret,
// for a caller copying the sign-in to another machine's `auth --import`.
int export_account(const Config& config) {
    account::TokenStore store(config.config_dir());
    std::optional<account::StoredAccount> stored = store.load();
    const account::StoredAccount account = stored ? *stored : sign_in_from_steam(config);
    std::printf("%s\n", account::account_json(account).c_str());
    return 0;
}

// Says whether an account is stored, offline: its name on stdout and 0, else 1.
int account_status(const Config& config) {
    account::TokenStore store(config.config_dir());
    const std::optional<account::StoredAccount> stored = store.load();
    if (!stored) {
        std::fprintf(stderr, "no account is stored; sign in with `fumarole auth`\n");
        return 1;
    }
    std::printf("%s\n", stored->account_name.c_str());
    return 0;
}

// Signs in with the account `auth --export` printed elsewhere, read from stdin.
int import_account(const Config& config) {
    std::string text{std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>()};
    return keep_signed_in(config, account::account_from_json(text));
}

int list(const Config& config, bool json) {
    account::TokenStore store(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(store));
    account::Licences licences(session);
    std::vector<std::uint32_t> ids(licences.owned_apps().begin(), licences.owned_apps().end());
    std::string out = "[";
    for (const account::AppInfo& app : licences.describe(ids)) {
        if (app.type != "Game" && app.type != "game") {
            continue;
        }
        if (!json) {
            std::printf("%u\t%s\n", app.app_id, app.name.c_str());
            continue;
        }
        out += (out.size() == 1 ? "" : ",");
        out += "{\"app_id\":" + std::to_string(app.app_id) +
               ",\"name\":" + lucent::text::json_quote(app.name) + ",\"os\":[";
        std::string_view oslist = app.oslist;
        bool first = true;
        while (!oslist.empty()) {
            std::size_t comma = oslist.find(',');
            std::string_view os = oslist.substr(0, comma);
            if (!os.empty()) {
                out += (first ? "" : ",") + lucent::text::json_quote(os);
                first = false;
            }
            oslist = comma == std::string_view::npos ? "" : oslist.substr(comma + 1);
        }
        out += "]}";
    }
    if (json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

// Prints the account's web login as JSON for a caller that signs in to a site through Steam.
int web_session(const Config& config) {
    account::TokenStore store(config.config_dir());
    account::StoredAccount stored = stored_or_throw(store);
    cm::Client client;
    account::Session session(client, stored);
    account::WebLogin login = account::web_login(session, stored);
    std::printf("{\"steamid\":\"%s\",\"steamLoginSecure\":%s}\n",
                std::to_string(login.steam_id).c_str(),
                lucent::text::json_quote(login.login_secure).c_str());
    return 0;
}

int ticket(const Config& config, std::uint32_t app_id) {
    account::TokenStore store(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(store));
    account::Licences licences(session);
    lucent::info("ticket", "app {} owned per licence list: {}", app_id,
                 licences.owns(app_id) ? "yes" : "no");

    account::Tickets tickets(session);
    auto ownership = tickets.app_ownership_ticket(app_id);
    if (ownership.eresult != cm::kResultOk) {
        lucent::info("ticket", "app ownership ticket refused: EResult {}", ownership.eresult);
    } else {
        auto check = account::Tickets::inspect(ownership.bytes);
        long hours_left = (static_cast<long>(check.expires) - std::time(nullptr)) / 3600;
        lucent::info("ticket",
                     "app ownership ticket: {} bytes, well-formed {}, steam id matches {}, app id "
                     "matches {}, expires in {} h",
                     ownership.bytes.size(), check.well_formed,
                     check.steam_id == session.steam_id(), check.app_id == app_id, hours_left);
    }

    auto encrypted = tickets.encrypted_app_ticket(app_id, "");
    if (encrypted.eresult != cm::kResultOk) {
        lucent::info("ticket", "encrypted app ticket refused: EResult {}", encrypted.eresult);
    } else {
        lucent::info("ticket", "encrypted app ticket: version {}, {} bytes, crc valid {}",
                     encrypted.ticket.ticket_version_no(),
                     encrypted.ticket.encrypted_ticket().size(),
                     account::Tickets::crc_matches(encrypted.ticket));
    }
    return 0;
}

// Read-only: the account's stats and achievements for an app as Steam holds them.
int stats(const Config& config, std::uint32_t app_id) {
    account::TokenStore tokens(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(tokens));
    stats::UserStats user_stats(client, app_id, session.steam_id());
    int eresult = user_stats.load();
    if (eresult != cm::kResultOk) {
        throw std::runtime_error("Steam refused the stats of app " + std::to_string(app_id) +
                                 ": EResult " + std::to_string(eresult));
    }
    for (std::size_t i = 0; i < user_stats.achievement_count(); ++i) {
        std::optional<stats::Achievement> achievement =
            user_stats.achievement(user_stats.achievement_name(i));
        if (!achievement) {
            continue;
        }
        std::printf("achievement\t%s\t%s\t%s\n", achievement->name.c_str(),
                    achievement->achieved ? "unlocked" : "locked",
                    achievement->display_name.c_str());
    }
    for (const std::string& name : user_stats.stat_names()) {
        if (std::optional<std::int32_t> value = user_stats.int_stat(name)) {
            std::printf("stat\t%s\t%d\n", name.c_str(), *value);
        } else if (std::optional<float> number = user_stats.float_stat(name)) {
            std::printf("stat\t%s\t%g\n", name.c_str(), static_cast<double>(*number));
        }
    }
    return 0;
}

struct CloudArguments {
    std::uint32_t app_id = 0;
    // The build whose folder holds game-relative saves; empty is the preferred build.
    std::string os;
    CloudRequest request;
    std::optional<std::filesystem::path> backup;
    // The game has exited: signal the exit sync as Steam does.
    bool exited = false;
    bool json = false;
};

// The app's Steam Cloud synced with this machine, or with `--backup DIR` copied whole into DIR.
// Exit status 3 when conflicts stopped the sync.
int cloud_files(const Config& config, const CloudArguments& arguments) {
    account::TokenStore tokens(config.config_dir());
    cm::Client client;
    // After the game, continue the client instance that signalled its launch.
    std::uint64_t instance =
        arguments.exited
            ? cloud::LaunchRecord(
                  userdata::AppUserData(config.data_dir(), arguments.app_id).launch_record())
                  .load()
                  .value_or(0)
            : 0;
    account::Session session(client, stored_or_throw(tokens), instance);
    if (arguments.backup) {
        cloud::CloudService service(session);
        cloud::back_up(service, arguments.app_id, *arguments.backup);
        return 0;
    }
    kv::Node info = account::ProductInfo(client).app(arguments.app_id);
    AppCloud cloud(config, session, arguments.app_id, info,
                   content::InstallStore(config.data_dir()).load(arguments.app_id, arguments.os));
    cloud::SyncReport report = cloud.sync(arguments.request, arguments.exited);
    if (!report.conflicts.empty()) {
        if (arguments.json) {
            std::printf("%s\n", conflicts_json(arguments.app_id, report).c_str());
        }
        return kConflictStatus;
    }
    if (arguments.exited) {
        cloud.signal_exit_sync_done(report);
    }
    return 0;
}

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
               state + "\",\"build_id\":" + lucent::text::json_quote(record.build_id) + "}";
    }
    if (json) {
        std::printf("%s]\n", out.c_str());
    }
    return 0;
}

struct InstallArguments {
    content::InstallRequest request;
    bool json = false;
};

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

struct BuildArguments {
    std::uint32_t app_id = 0;
    std::string os;
    bool json = false;
};

// Whether two install folders are the same, however each is spelt.
bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code error;
    return std::filesystem::weakly_canonical(a, error) ==
           std::filesystem::weakly_canonical(b, error);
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

struct LaunchArguments {
    std::uint32_t app_id = 0;
    // The build to launch; empty is the preferred build.
    std::string os;
    launch::WineLaunchRequest request;
    CloudRequest cloud;
    bool json = false;
};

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

// Signs in, signals the launch and syncs the cloud, then runs the game (a Windows install under
// Wine, a macOS install natively under steam-host) and syncs again after it exits. With `--json` it
// prints the command instead of running it; the caller runs
// `fumarole cloud <appid> --exited` after the game exits.
// A macOS build on macOS, which runs without Wine.
bool runs_natively(const content::InstallRecord& record) {
#ifdef __APPLE__
    return record.platform.os == "macos";
#else
    (void)record;
    return false;
#endif
}

// Only Windows builds run here, under Wine, and on macOS its own builds too.
void refuse_foreign_build(const content::InstallRecord& record) {
    if (record.platform.os != "windows" && !runs_natively(record)) {
        throw std::runtime_error("app " + std::to_string(record.app_id) + " is a " +
                                 record.platform.os +
                                 " install, which does not launch on this system");
    }
}

int launch_app(const Config& config, const LaunchArguments& arguments) {
    content::InstallStore store(config.data_dir());
    std::optional<content::InstallRecord> record = store.load(arguments.app_id, arguments.os);
    // A game Steam installed runs from Steam's library when fumarole has no install of its own.
    std::optional<content::SteamInstall> steam_install;
    if (!record && !arguments.os.empty() && !store.builds(arguments.app_id).empty()) {
        throw std::runtime_error("app " + std::to_string(arguments.app_id) + " has no " +
                                 arguments.os + " build installed by fumarole");
    }
    if (!record) {
        steam_install = content::find_steam_install(arguments.app_id, config.steam_roots());
        if (!steam_install) {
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
    {
        account::TokenStore tokens(config.config_dir());
        cm::Client client;
        account::Session session(client, stored_or_throw(tokens));
        account::Licences licences(session);
        kv::Node info = account::ProductInfo(client).app(arguments.app_id);
        if (steam_install) {
            record = content::record_of(*steam_install, info);
            lucent::info("launch", "app {}: Steam's {} install at {}", arguments.app_id,
                         record->platform.os, record->path.string());
        }
        refuse_foreign_build(*record);
        option = launch::choose_launch_option(info, record->platform, licences);
        redistributables = content::redistributables_of(info, record->platform, store);
        for (std::uint32_t depot : redistributables.missing) {
            lucent::warn("launch",
                         "app {}: redistributable depot {} is not installed; run `fumarole install "
                         "{}` to fetch it",
                         arguments.app_id, depot, arguments.app_id);
        }
        // A SteamStub strong-mode game needs Valve's signed steamclient in its process. Provision
        // it (appid 1007) on demand and point the launcher's shell mode at it.
        if (option && launch::needs_signed_steamclient(
                          launch::resolve_install_path(record->path, option->executable))) {
            std::optional<std::filesystem::path> genuine = launch::genuine_steamclient_dir(store);
            if (!genuine) {
                lucent::info("launch",
                             "app {}: SteamStub game; installing Valve's signed steamclient "
                             "(appid {})",
                             arguments.app_id, launch::kSteamworksRedistAppId);
                content::Installer installer(session, store, config.data_dir() / "apps");
                content::InstallRequest redist;
                redist.app_id = launch::kSteamworksRedistAppId;
                redist.platform.os = "windows";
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
#ifdef __APPLE__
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
    }
#endif
    if (!native) {
        launch::WineCommand command =
            launch::WineLauncher(config).prepare(*record, *option, wine_request, redistributables);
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
    CloudArguments after;
    after.app_id = arguments.app_id;
    after.os = steam_install ? std::string() : record->platform.os;
    after.request.upload = arguments.cloud.upload;
    after.exited = true;
    int synced = 0;
    try {
        synced = cloud_files(config, after);
    } catch (const std::runtime_error& failure) {
        // The game ran: its status stands, and the next launch tries the upload again.
        lucent::warn("launch", "app {}: exit cloud sync failed: {}", arguments.app_id,
                     failure.what());
    }
    return synced != 0 ? synced : status;
}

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

std::optional<std::uint32_t> parse_app_id(std::string_view text) {
    std::uint32_t app_id = 0;
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), app_id);
    if (ec != std::errc() || ptr != text.data() + text.size() || app_id == 0) {
        return std::nullopt;
    }
    return app_id;
}

bool is_os(std::string_view os) {
    return os == "windows" || os == "macos" || os == "linux";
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

std::optional<CloudArguments> parse_cloud(int argc, char** argv) {
    if (argc < 3) {
        return std::nullopt;
    }
    CloudArguments arguments;
    std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
    if (!app_id) {
        return std::nullopt;
    }
    arguments.app_id = *app_id;
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--no-cloud-upload") {
            arguments.request.upload = false;
        } else if (flag == "--exited") {
            arguments.exited = true;
        } else if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--keep" && i + 1 < argc) {
            arguments.request.keep = parse_keep(argv[++i]);
            if (!arguments.request.keep) {
                return std::nullopt;
            }
        } else if (flag == "--backup" && i + 1 < argc && argc == 5) {
            arguments.backup = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

std::optional<LaunchArguments> parse_launch(int argc, char** argv) {
    if (argc < 3) {
        return std::nullopt;
    }
    LaunchArguments arguments;
    std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
    if (!app_id) {
        return std::nullopt;
    }
    arguments.app_id = *app_id;
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--os" && i + 1 < argc && is_os(argv[i + 1])) {
            arguments.os = argv[++i];
        } else if (flag == "--wine" && i + 1 < argc) {
            arguments.request.wine = std::filesystem::path(argv[++i]);
        } else if (flag == "--wrapper" && i + 1 < argc) {
            arguments.request.wrapper = std::filesystem::path(argv[++i]);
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
    return arguments;
}

struct PrefixArguments {
    bool start = false;
    launch::WineLaunchRequest request;
};

// `start|stop <appid> [--os windows] [--wine WINE] [--wrapper PROGRAM]`. Every Windows game shares
// one prefix, so the app id only has to be valid.
std::optional<PrefixArguments> parse_prefix(int argc, char** argv) {
    if (argc < 4 || !parse_app_id(argv[3])) {
        return std::nullopt;
    }
    PrefixArguments arguments;
    const std::string_view verb(argv[2]);
    if (verb != "start" && verb != "stop") {
        return std::nullopt;
    }
    arguments.start = verb == "start";
    for (int i = 4; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--os" && i + 1 < argc && std::string_view(argv[i + 1]) == "windows") {
            ++i;
        } else if (flag == "--wine" && i + 1 < argc) {
            arguments.request.wine = std::filesystem::path(argv[++i]);
        } else if (flag == "--wrapper" && i + 1 < argc) {
            arguments.request.wrapper = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

// The shared prefix's Wine session, brought up before its games or ended after them
// (launch/prefix_session.h).
int prefix(const Config& config, const PrefixArguments& arguments) {
    const launch::WineLauncher launcher(config);
    if (arguments.start) {
        launch::start_prefix_session(launcher.prefix_session(arguments.request));
    } else {
        launch::stop_prefix_session(launcher.prefix_command(arguments.request));
    }
    return 0;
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
        content::uninstall(content::InstallStore(config.data_dir()), arguments->app_id,
                           arguments->os);
        return 0;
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
