#include "account/licences.h"

#include "kv/key_values.h"

#include <lucent/log.h>

#include <array>
#include <cctype>
#include <charconv>
#include <stdexcept>
#include <string_view>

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

std::vector<PackageRequest> active_packages(const CMsgClientLicenseList& list) {
    if (list.licenses().empty()) {
        throw std::runtime_error("Steam sent a licence list without licences; try again later");
    }
    std::vector<PackageRequest> packages;
    for (const auto& licence : list.licenses()) {
        if ((licence.flags() & kLicenceInactive) == 0) {
            packages.push_back({licence.package_id(), licence.access_token()});
        }
    }
    return packages;
}

Licences::Licences(Session& session) : session_(session), product_info_(session.client()) {
    resolve();
}

bool Licences::obtain(std::uint32_t app_id) {
    if (!owns(app_id) && session_.request_free_licence(app_id)) {
        resolve();
    }
    return owns(app_id);
}

void Licences::resolve() {
    const CMsgClientLicenseList& list = session_.licence_list();
    const std::vector<PackageRequest> requests = account::active_packages(list);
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

std::string app_oslist(const kv::Node& app) {
    if (const std::string_view own = app.text("common/oslist"); !own.empty()) {
        return std::string(own);
    }
    constexpr std::array<std::string_view, 3> systems{"windows", "macos", "linux"};
    std::array<bool, systems.size()> found{};
    if (const kv::Node* depots = app.find("depots")) {
        for (const kv::Node& depot : depots->children) {
            if (depot.key.empty() || !std::isdigit(static_cast<unsigned char>(depot.key.front()))) {
                continue;
            }
            const std::string_view oslist = depot.text("config/oslist");
            for (std::size_t i = 0; i < systems.size(); ++i) {
                found[i] = found[i] || oslist.find(systems[i]) != std::string_view::npos;
            }
        }
    }
    std::string out;
    for (std::size_t i = 0; i < systems.size(); ++i) {
        if (found[i]) {
            out += out.empty() ? "" : ",";
            out += systems[i];
        }
    }
    // Steam takes an app that names no system anywhere as a Windows app.
    return out.empty() ? std::string("windows") : out;
}

std::vector<AppInfo> Licences::describe(std::span<const std::uint32_t> app_ids) {
    std::vector<AppInfo> out;
    for (const auto& [app_id, app] : product_info_.apps(app_ids)) {
        AppInfo info;
        info.app_id = app_id;
        info.name = app.text("common/name");
        info.type = app.text("common/type");
        info.oslist = app_oslist(app);
        out.push_back(std::move(info));
    }
    return out;
}

} // namespace fumarole::account
