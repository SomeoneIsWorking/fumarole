#pragma once

#include "kv/key_values.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::cloud {

// ERemoteStoragePlatform bits.
inline constexpr std::uint32_t kPlatformWindows = 1U << 0U;
inline constexpr std::uint32_t kPlatformAll = 0xFFFFFFFFU;

// One Auto-Cloud rule from the app info's `ufs/savefiles`: files under `root` (a Steam root name
// such as `WinAppDataRoaming`) + `path` whose names match `pattern`.
struct SaveLocation {
    std::string root;
    // '/'-separated, no leading or trailing separator; account tokens already filled in.
    std::string path;
    std::string pattern;
    bool recursive = false;
    std::uint32_t platforms = kPlatformAll;

    // The cloud path prefix of the location's files: `%root%path/`, or `%root%` for an empty path.
    std::string cloud_prefix() const;
};

// The app's Auto-Cloud rules; `{64BitSteamID}` and `{Steam3AccountID}` in a path become the
// account's.
std::vector<SaveLocation> save_locations(const kv::Node& app, std::uint64_t steam_id);

} // namespace fumarole::cloud
