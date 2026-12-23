#pragma once

#include "content/install_store.h"
#include "kv/key_values.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::content {

// A game as Steam's manifest of it (<library>/steamapps/appmanifest_<appid>.acf) records it.
struct SteamInstall {
    std::uint32_t app_id = 0;
    std::string name;
    std::filesystem::path library;
    // <library>/steamapps/common/<installdir>
    std::filesystem::path path;
    std::string build_id;
    std::vector<InstalledDepot> depots;
    // The manifest's "AppState".
    kv::Node state;

    bool fully_installed() const;
    // Steam has begun an update it has not finished.
    bool update_started() const;
};

// The folder a library keeps its games in.
std::filesystem::path common_folder(const std::filesystem::path& library);

std::filesystem::path steam_manifest_path(const std::filesystem::path& library,
                                          std::uint32_t app_id);

// What Steam's manifest of `app_id` in `library` says; nothing when there is none.
std::optional<SteamInstall> read_steam_install(const std::filesystem::path& library,
                                               std::uint32_t app_id);

// Every app Steam has a manifest of in `library`.
std::vector<SteamInstall> steam_installs_in(const std::filesystem::path& library);

// The record a launch takes for `install`. Steam's manifest does not name the build's OS, so it
// comes from `app_info` (an "appinfo" node): the oslist of an installed depot that has one, as a
// Windows build Steam installed for Proton has; else the app's own oslist when it names one OS;
// else the host's.
InstallRecord record_of(const SteamInstall& install, const kv::Node& app_info);

// Whether Steam's install is the same OS's build as `record`: they share a depot, one made for
// that OS alone where the record has such.
bool same_build(const InstallRecord& record, const SteamInstall& install);

// The manifest Steam would have of `record`'s build, fully installed, keeping what an earlier one
// (`record.steam_state`) said that fumarole does not decide. `scripts` are the depots' install
// scripts by depot id.
kv::Node app_state(const InstallRecord& record, const std::map<std::uint32_t, std::string>& scripts,
                   std::chrono::sys_seconds now);

} // namespace fumarole::content
