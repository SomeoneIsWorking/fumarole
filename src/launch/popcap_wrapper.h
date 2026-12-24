#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launch {

// PopCap's Steam wrapper (`properties/partner.xml`): with `VistaCompliant` set it relaunches the
// game with `-changedir="<folder>\"`, whose trailing backslash escapes the closing quote, so the
// game refuses it. Given `-changedir` itself, the wrapper passes that on and the game starts.
inline constexpr std::string_view kChangedirArgument = "-changedir";

bool popcap_wrapper_needs_changedir(const std::filesystem::path& install_dir);

// What the wrapped game's settings need in the prefix, from the game's own files.
struct PopcapSettings {
    // The programs the wrapper copies the game to and runs it as (`popcapgame1.exe`, ...). Every
    // PopCap game shares these names.
    std::vector<std::string> processes;
    // Whether `compat.cfg` picks the start-up resolution by the GPU's vendor and the screen height.
    bool picks_resolution = false;
    // Such a game reads its settings at start-up from `start_key`, before partner.xml moves them to
    // `kept_key`. Both under HKCU; empty when partner.xml names no key of its own.
    std::string start_key;
    std::string kept_key;
};

// Empty for a game without the wrapper.
PopcapSettings popcap_settings(const std::filesystem::path& executable);

} // namespace fumarole::launch
