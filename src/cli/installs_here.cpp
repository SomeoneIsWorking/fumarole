#include "cli/installs_here.h"

#include "account/product_info.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cm/client.h"
#include "content/installer.h"
#include "content/steam_client.h"

#include <algorithm>

namespace fumarole::cli {

content::Installs installs_here(const Config& config) {
    return {content::InstallStore(config.data_dir()),
            content::SteamLibraries(config.steam_roots(), config.library_choice(),
                                    content::steam_client_running)};
}

std::optional<content::InstallRecord> find_install(const Config& config,
                                                   const content::Installs& installs,
                                                   std::uint32_t app_id, const std::string& os,
                                                   InstallNeeds needs) {
    std::optional<content::InstallRecord> record = installs.load(app_id, os);
    const bool facts = needs.steam_facts && !(record && record->facts.known());
    const bool manifests =
        needs.manifests &&
        (!record || (record->complete &&
                     std::ranges::any_of(record->depots, [&](const content::InstalledDepot& depot) {
                         return !installs.store().has_manifest(depot.depot_id, depot.manifest_id);
                     })));
    if (record && !facts && !manifests) {
        return record;
    }
    if (!record) {
        const std::optional<content::SteamInstall> steam = installs.libraries().find(app_id);
        if (!steam || !steam->fully_installed()) {
            return std::nullopt;
        }
    }
    const account::StoredSignIn sign_in(config.config_dir());
    cm::Client client;
    account::Session session(client, sign_in);
    const kv::Node info = account::ProductInfo(session.client()).app(app_id);
    if (!record) {
        record = installs.steams(app_id, os, info);
    }
    if (record && facts) {
        installs.describe(*record, info, session);
    }
    if (record && manifests) {
        content::Installer(session, installs, config.data_dir() / "apps")
            .store_manifests(*record, info);
    }
    return record;
}

} // namespace fumarole::cli
