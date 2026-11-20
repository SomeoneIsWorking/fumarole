#include "account/licences.h"

#include "kv/key_values.h"

#include <lucent/log.h>

#include <charconv>
#include <stdexcept>

namespace fumarole::account {

namespace {

// ELicenseFlags that mean the licence grants nothing now.
constexpr std::uint32_t kLicenceInactive = 0x04U     // Pending
                                           | 0x08U   // Expired
                                           | 0x10U   // CancelledByUser
                                           | 0x20U   // CancelledByAdmin
                                           | 0x400U  // CancelledByFriendlyFraudLock
                                           | 0x800U; // NotActivated

std::uint32_t to_u32(std::string_view text) {
    std::uint32_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

} // namespace

Licences::Licences(Session& session) : session_(session), product_info_(session.client()) {
    const CMsgClientLicenseList& list = session_.licence_list();
    std::vector<PackageRequest> requests;
    for (const auto& licence : list.licenses()) {
        if ((licence.flags() & kLicenceInactive) != 0) {
            continue;
        }
        requests.push_back({licence.package_id(), licence.access_token()});
    }
    active_packages_ = requests.size();
    for (const auto& [package_id, package] : product_info_.packages(requests)) {
        if (const kv::Node* apps = package.find("appids")) {
            for (const kv::Node& app : apps->children) {
                owned_apps_.insert(to_u32(app.value));
            }
        }
        if (const kv::Node* depots = package.find("depotids")) {
            for (const kv::Node& depot : depots->children) {
                owned_depots_.insert(to_u32(depot.value));
            }
        }
    }
    lucent::info("licences", "{} licences, {} active, {} apps, {} depots", list.licenses_size(),
                 active_packages_, owned_apps_.size(), owned_depots_.size());
}

std::vector<AppInfo> Licences::describe(std::span<const std::uint32_t> app_ids) {
    std::vector<AppInfo> out;
    for (const auto& [app_id, app] : product_info_.apps(app_ids)) {
        AppInfo info;
        info.app_id = app_id;
        info.name = app.text("common/name");
        info.type = app.text("common/type");
        info.oslist = app.text("common/oslist");
        out.push_back(std::move(info));
    }
    return out;
}

} // namespace fumarole::account
