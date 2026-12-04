#pragma once

#include <string>

namespace fumarole::launcher {

// Whether this process runs under Wine (its ntdll exports wine_get_version).
bool running_on_wine();
// Whether this 32-bit process runs on 64-bit Windows (a 64-bit Wine prefix).
bool is_64bit_windows();
// The running Windows as Steam's install scripts name it in `OSType` ("Windows XP"), empty for one
// they have no name for.
std::wstring windows_name();

} // namespace fumarole::launcher
