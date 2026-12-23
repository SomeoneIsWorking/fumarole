#include "cli/library_command.h"

#include "account/licences.h"
#include "account/product_info.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cm/client.h"
#include "content/install_store.h"
#include "content/steam_installs.h"
#include "content/updates.h"
#include "launch/launch_option.h"

#include <lucent/text.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::cli {

namespace {

// The installs on disk, fumarole's and the desktop Steam client's. A Steam install fumarole has
// updated is fumarole's record.
struct Installs {
    std::vector<content::InstallRecord> own;
    std::vector<content::SteamInstall> steam;

    bool empty() const {
        return own.empty() && steam.empty();
    }
};

// One install checked against the public branch on Steam's servers.
struct CheckedInstall {
    content::InstallRecord record;
    const char* source;
    std::string latest;
    bool behind;
    // The launch options Steam asks the player to pick from.
    std::vector<launch::LaunchOption> options;
};

// Whether two install folders are the same, however each is spelt.
bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code error;
    return std::filesystem::weakly_canonical(a, error) ==
           std::filesystem::weakly_canonical(b, error);
}

std::vector<account::AppInfo> owned_games(account::Licences& licences) {
    std::vector<account::AppInfo> games = licences.describe(
        std::vector<std::uint32_t>(licences.owned_apps().begin(), licences.owned_apps().end()));
    std::erase_if(games, [](const account::AppInfo& app) {
        return app.type != "Game" && app.type != "game";
    });
    return games;
}

std::string owned_json(const std::vector<account::AppInfo>& games) {
    std::string out = "[";
    for (const account::AppInfo& app : games) {
        out += (out.size() == 1 ? "" : ",");
        out += "{\"app_id\":" + std::to_string(app.app_id) +
               ",\"name\":" + lucent::text::json_quote(app.name) + ",\"os\":[";
        std::string_view oslist = app.oslist;
        bool first = true;
        while (!oslist.empty()) {
            const std::size_t comma = oslist.find(',');
            const std::string_view os = oslist.substr(0, comma);
            if (!os.empty()) {
                out += (first ? "" : ",") + lucent::text::json_quote(os);
                first = false;
            }
            oslist = comma == std::string_view::npos ? "" : oslist.substr(comma + 1);
        }
        out += "]}";
    }
    return out + "]";
}

Installs installs_here(const Config& config) {
    Installs installs{content::InstallStore(config.data_dir()).all(),
                      content::steam_installs(config.steam_roots())};
    std::erase_if(installs.own, [](const content::InstallRecord& record) {
        return !record.complete;
    });
    std::erase_if(installs.steam, [&installs](const content::SteamInstall& install) {
        return std::ranges::any_of(installs.own, [&install](const content::InstallRecord& known) {
            return known.app_id == install.app_id && same_folder(known.path, install.path);
        });
    });
    return installs;
}

std::vector<CheckedInstall> check(account::Session& session, const account::Licences& licences,
                                  Installs installs) {
    if (installs.empty()) {
        return {};
    }
    std::vector<std::uint32_t> ids;
    ids.reserve(installs.own.size() + installs.steam.size());
    for (const content::InstallRecord& record : installs.own) {
        ids.push_back(record.app_id);
    }
    for (const content::SteamInstall& install : installs.steam) {
        ids.push_back(install.app_id);
    }
    std::ranges::sort(ids);
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    const std::map<std::uint32_t, kv::Node> infos =
        account::ProductInfo(session.client()).apps(ids);
    std::vector<CheckedInstall> checked;
    const auto add = [&checked, &licences](content::InstallRecord record, const char* source,
                                           const kv::Node& info) {
        const bool behind = content::behind(record.depots, info);
        std::vector<launch::LaunchOption> options =
            launch::offered_launch_options(info, record.platform, licences);
        checked.push_back(
            {std::move(record), source, content::latest_build(info), behind, std::move(options)});
    };
    for (content::InstallRecord& record : installs.own) {
        if (const auto info = infos.find(record.app_id); info != infos.end()) {
            add(std::move(record), "fumarole", info->second);
        }
    }
    for (const content::SteamInstall& install : installs.steam) {
        if (const auto info = infos.find(install.app_id); info != infos.end()) {
            add(content::record_of(install, info->second), "steam", info->second);
        }
    }
    return checked;
}

std::string updates_json(const std::vector<CheckedInstall>& checked) {
    std::string out = "[";
    for (const CheckedInstall& install : checked) {
        const content::InstallRecord& record = install.record;
        out += (out.size() == 1 ? "" : ",");
        out += "{\"app_id\":" + std::to_string(record.app_id) +
               ",\"name\":" + lucent::text::json_quote(record.name) +
               ",\"os\":" + lucent::text::json_quote(record.platform.os) +
               ",\"path\":" + lucent::text::json_quote(record.path.string()) + ",\"source\":\"" +
               install.source + "\",\"build_id\":" + lucent::text::json_quote(record.build_id) +
               ",\"latest_build_id\":" + lucent::text::json_quote(install.latest) +
               ",\"update\":" + (install.behind ? "true" : "false") + ",\"launch\":[";
        for (const launch::LaunchOption& option : install.options) {
            out += (out.back() == '[' ? "" : ",");
            out += "{\"key\":" + lucent::text::json_quote(option.key) +
                   ",\"description\":" + lucent::text::json_quote(option.description) + "}";
        }
        out += "]}";
    }
    return out + "]";
}

} // namespace

int list(const Config& config, bool json) {
    const account::StoredSignIn sign_in(config.config_dir());
    cm::Client client;
    account::Session session(client, sign_in);
    account::Licences licences(session);
    const std::vector<account::AppInfo> games = owned_games(licences);
    if (json) {
        std::printf("%s\n", owned_json(games).c_str());
        return 0;
    }
    for (const account::AppInfo& app : games) {
        std::printf("%u\t%s\n", app.app_id, app.name.c_str());
    }
    return 0;
}

int updates(const Config& config, bool json) {
    Installs installs = installs_here(config);
    std::vector<CheckedInstall> checked;
    // Nothing installed is nothing to ask Steam about, so no logon.
    if (!installs.empty()) {
        const account::StoredSignIn sign_in(config.config_dir());
        cm::Client client;
        account::Session session(client, sign_in);
        const account::Licences licences(session);
        checked = check(session, licences, std::move(installs));
    }
    if (json) {
        std::printf("%s\n", updates_json(checked).c_str());
        return 0;
    }
    for (const CheckedInstall& install : checked) {
        const content::InstallRecord& record = install.record;
        std::printf("%u\t%s\t%s\t%s\t%s\t%s\n", record.app_id, record.platform.os.c_str(),
                    install.source, install.behind ? "update" : "current", install.latest.c_str(),
                    record.path.string().c_str());
    }
    return 0;
}

int library(const Config& config) {
    const account::StoredSignIn sign_in(config.config_dir());
    cm::Client client;
    account::Session session(client, sign_in);
    account::Licences licences(session);
    const std::string owned = owned_json(owned_games(licences));
    const std::string behind = updates_json(check(session, licences, installs_here(config)));
    std::printf("{\"owned\":%s,\"updates\":%s}\n", owned.c_str(), behind.c_str());
    return 0;
}

} // namespace fumarole::cli
