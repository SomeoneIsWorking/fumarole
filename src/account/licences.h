#pragma once

#include "account/product_info.h"
#include "account/session.h"

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace fumarole::account {

struct AppInfo {
    std::uint32_t app_id = 0;
    std::string name;
    std::string type;
    // The systems it ships for (`app_oslist`).
    std::string oslist;
};

// The systems an app ships for in Steam's oslist spelling ("windows,macos,linux" or a part):
// its common/oslist, else the systems its depots name, else Windows, as Steam takes such an app.
std::string app_oslist(const kv::Node& app);

// The packages of the list's active licences. Throws for a list without licences: Steam grants
// every account its package 0, so such a list is no answer.
std::vector<PackageRequest> active_packages(const CMsgClientLicenseList& list);

// What the account owns: its active licences resolved to app ids through PICS package info.
class Licences {
  public:
    explicit Licences(Session& session);

    // `owns`, after asking Steam for the app's free licence when the account has none.
    bool obtain(std::uint32_t app_id);
    bool owns(std::uint32_t app_id) const {
        return owned_apps_.contains(app_id);
    }
    const std::set<std::uint32_t>& owned_apps() const {
        return owned_apps_;
    }
    // Depots granted by the active licences' packages.
    bool owns_depot(std::uint32_t depot_id) const {
        return owned_depots_.contains(depot_id);
    }
    std::size_t active_packages() const {
        return active_packages_;
    }
    // Names and types from PICS app info.
    std::vector<AppInfo> describe(std::span<const std::uint32_t> app_ids);

  private:
    // Resolves the session's licence list to the apps and depots it grants.
    void resolve();

    Session& session_;
    ProductInfo product_info_;
    std::set<std::uint32_t> owned_apps_;
    std::set<std::uint32_t> owned_depots_;
    std::size_t active_packages_ = 0;
};

} // namespace fumarole::account
