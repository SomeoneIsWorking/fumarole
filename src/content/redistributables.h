#pragma once

#include "content/install_store.h"
#include "content/platform.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace fumarole::content {

// An install script Steam runs before a game starts, from one of the app's shared-install depots,
// and the folder its source app is installed in (the script's `%INSTALLDIR%`).
struct InstallScript {
    std::filesystem::path script;
    std::filesystem::path install_dir;
};

struct Redistributables {
    // In the app info order of their depots.
    std::vector<InstallScript> scripts;
    // Shared depots the app lists that fumarole has not installed.
    std::vector<std::uint32_t> missing;
};

// The app's redistributables as fumarole installed them (`fumarole install` fetches them with the
// game), read from the saved manifests.
Redistributables redistributables_of(const kv::Node& app_info, const Platform& platform,
                                     const InstallStore& store);

} // namespace fumarole::content
