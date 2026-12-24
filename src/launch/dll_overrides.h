#pragma once

#include <string>
#include <string_view>

namespace fumarole::launch {

// The variable Wine reads which of its DLLs to replace or leave out from.
inline constexpr const char* kDllOverridesVariable = "WINEDLLOVERRIDES";

// `added` after what `overrides` already says; Wine takes the last word on a DLL both name.
std::string with_dll_overrides(std::string_view overrides, std::string_view added);

} // namespace fumarole::launch
