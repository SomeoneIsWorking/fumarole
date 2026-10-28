#include "account/licences.h"
#include "account/qr_sign_in.h"
#include "account/session.h"
#include "account/steam_login.h"
#include "account/tickets.h"
#include "account/token_store.h"
#include "cm/client.h"
#include "config/config.h"

#include <lucent/log.h>

#include <charconv>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace fumarole::cli {

namespace {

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

account::StoredAccount sign_in_by_qr(const Config& config) {
    account::QrSignIn sign_in(config.scratch_dir() / "auth" / "qr.png");
    return sign_in.run(std::chrono::minutes(90));
}

int auth(const Config& config, bool from_steam) {
    account::TokenStore store(config.config_dir());
    account::StoredAccount signed_in =
        from_steam ? sign_in_from_steam(config) : sign_in_by_qr(config);
    {
        cm::Client client;
        account::Session session(client, signed_in);
        signed_in.steam_id = session.steam_id();
    }
    store.save(signed_in);
    lucent::info("auth", "refresh token stored in {}", store.path().string());
    return 0;
}

int list(const Config& config) {
    account::TokenStore store(config.config_dir());
    cm::Client client;
    account::Session session(client, stored_or_throw(store));
    account::Licences licences(session);
    std::vector<std::uint32_t> ids(licences.owned_apps().begin(), licences.owned_apps().end());
    for (const account::AppInfo& app : licences.describe(ids)) {
        if (app.type == "Game" || app.type == "game") {
            std::printf("%u\t%s\n", app.app_id, app.name.c_str());
        }
    }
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

int usage() {
    std::fprintf(stderr, "usage: fumarole auth [--from-steam] | list | ticket <appid>\n");
    return 2;
}

int run(int argc, char** argv) {
    if (argc < 2) {
        return usage();
    }
    Config config = Config::from_environment();
    std::string command = argv[1];
    if (command == "auth") {
        bool from_steam = argc == 3 && std::string_view(argv[2]) == "--from-steam";
        if (argc == 3 && !from_steam) {
            return usage();
        }
        return auth(config, from_steam);
    }
    if (command == "list") {
        return list(config);
    }
    if (command == "ticket" && argc == 3) {
        std::uint32_t app_id = 0;
        std::string_view text(argv[2]);
        auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), app_id);
        if (ec != std::errc() || ptr != text.data() + text.size()) {
            return usage();
        }
        return ticket(config, app_id);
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
