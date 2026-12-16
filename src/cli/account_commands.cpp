#include "cli/account_commands.h"

#include "account/licences.h"
#include "account/qr_sign_in.h"
#include "account/session.h"
#include "account/steam_login.h"
#include "account/tickets.h"
#include "account/token_store.h"
#include "account/web_login.h"
#include "cli/signed_in_account.h"
#include "cm/client.h"
#include "stats/user_stats.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::cli {

namespace {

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

} // namespace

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

} // namespace fumarole::cli
