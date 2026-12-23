#pragma once

#include "account/session.h"
#include "content/install_store.h"
#include "content/steam_installs.h"
#include "content/steam_libraries.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::content {

// The games on this machine: fumarole's records and the Steam client's manifests as one list. An
// install both know is one, and what Steam did to it since is seen here.
class Installs {
  public:
    Installs(InstallStore store, SteamLibraries libraries);

    const InstallStore& store() const {
        return store_;
    }
    const SteamLibraries& libraries() const {
        return libraries_;
    }

    // fumarole's record of the app's build for `os` (empty: the preferred build) as it is now;
    // nothing when Steam uninstalled it or put another OS's build in its place.
    std::optional<InstallRecord> load(std::uint32_t app_id, std::string_view os) const;
    std::vector<InstallRecord> builds(std::uint32_t app_id) const;
    // Every build fumarole has a record of, by appid, then OS name.
    std::vector<InstallRecord> all() const;
    // The installs only Steam has a record of.
    std::vector<SteamInstall> steam_only() const;
    // Steam's install of the app as a record, when it is `os`'s build (empty: any).
    std::optional<InstallRecord> steams(std::uint32_t app_id, std::string_view os,
                                        const kv::Node& app_info) const;

    // Fills in what Steam's manifest of `record` needs from its app info.
    void describe(InstallRecord& record, const kv::Node& app_info, account::Session& session) const;
    // The install script of each of `record`'s depots that has one, as Steam names it.
    std::map<std::uint32_t, std::string> install_scripts(const InstallRecord& record) const;

    // Drops the records of builds of the app that are no longer here (`load`); how many.
    std::size_t forget_gone(std::uint32_t app_id, std::string_view os) const;

  private:
    // The tool Valve runs the app with on Linux, asked of Steam only where it decides anything.
    std::string valve_tool(std::uint32_t app_id, const std::string& systems,
                           account::Session& session) const;
    // `record` as the machine has it now.
    std::optional<InstallRecord> current(InstallRecord record) const;

    InstallStore store_;
    SteamLibraries libraries_;
};

} // namespace fumarole::content
