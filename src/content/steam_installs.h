#pragma once

#include "content/install_store.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::content {

// A game the desktop Steam client installed, read from its libraries and never changed.
struct SteamInstall {
    std::uint32_t app_id = 0;
    std::string name;
    // <library>/steamapps/common/<installdir>
    std::filesystem::path path;
    std::string build_id;
    std::vector<InstalledDepot> depots;
};

// `app_id` fully installed in a library of one of `steam_roots` (each root's
// steamapps/libraryfolders.vdf, then that library's appmanifest_<appid>.acf); nothing when Steam
// has not installed it or is still installing it.
std::optional<SteamInstall>
find_steam_install(std::uint32_t app_id, const std::vector<std::filesystem::path>& steam_roots);

// Every app fully installed in the libraries of `steam_roots`, each once.
std::vector<SteamInstall> steam_installs(const std::vector<std::filesystem::path>& steam_roots);

// The record a launch takes for `install`. Steam's manifest does not name the build's OS, so it
// comes from `app_info` (an "appinfo" node): the oslist of an installed depot that has one, as a
// Windows build Steam installed for Proton has; else the app's own oslist when it names one OS;
// else the host's.
InstallRecord record_of(const SteamInstall& install, const kv::Node& app_info);

} // namespace fumarole::content
