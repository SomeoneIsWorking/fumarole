#pragma once

#include <windows.h>

#include <optional>
#include <string>

namespace fumarole::launcher {

// A REG_SZ value of any length; nothing when it is missing or of another type.
std::optional<std::wstring> read_registry_string(HKEY root, const wchar_t* key,
                                                 const wchar_t* name);
// Creates the key if needed; `name` null is the key's default value. The Windows error, or 0.
LSTATUS write_registry_string(HKEY root, const wchar_t* key, const wchar_t* name,
                              const std::wstring& value);

} // namespace fumarole::launcher
