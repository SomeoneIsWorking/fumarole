#pragma once

#include <filesystem>
#include <string_view>

namespace fumarole::launch {

// PopCap's Steam wrapper (`properties/partner.xml`): with `VistaCompliant` set it relaunches the
// game with `-changedir="<folder>\"`, whose trailing backslash escapes the closing quote, so the
// game refuses it. Given `-changedir` itself, the wrapper passes that on and the game starts.
inline constexpr std::string_view kChangedirArgument = "-changedir";

bool popcap_wrapper_needs_changedir(const std::filesystem::path& install_dir);

} // namespace fumarole::launch
