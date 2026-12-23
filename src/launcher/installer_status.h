#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace fumarole::launcher {

// Windows Installer's exit codes that leave the product installed, which the bootstrappers around
// it (vc_redist, DXSETUP) pass on.
inline constexpr std::array<std::uint32_t, 4> kInstalledStatuses{
    0,    // installed
    1638, // another version is installed already, for a redistributable a newer one
    1641, // installed, a restart was started
    3010, // installed, a restart is needed
};

// Whether a redistributable's installer that ended with `status` left it installed.
constexpr bool left_installed(std::uint32_t status) {
    return std::ranges::find(kInstalledStatuses, status) != kInstalledStatuses.end();
}

} // namespace fumarole::launcher
