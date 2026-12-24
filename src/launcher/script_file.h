#pragma once

#include "kv/key_values.h"

#include <windows.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launcher {

// An installscript.vdf and the folder its %INSTALLDIR% stands for.
struct ScriptFile {
    std::wstring path;
    std::wstring install_dir;
};

// The scripts a `|`-separated list names (launch/launcher_contract.h); nothing when it is
// malformed.
std::optional<std::vector<ScriptFile>> script_files(const std::wstring& spec);

// A script's text; nothing, reported, when it cannot be read.
std::optional<std::string> script_text(const std::wstring& path);

std::wstring widen(std::string_view text);
std::wstring replace_all(std::wstring text, std::wstring_view token, const std::wstring& value);

// `HKEY_LOCAL_MACHINE\Software\...` as a root and subkey, in any letter case.
struct RegistryKey {
    HKEY root = nullptr;
    std::wstring path;
};
std::optional<RegistryKey> parse_key(const std::wstring& text);

inline constexpr std::wstring_view kInstallDirToken = L"%INSTALLDIR%";

} // namespace fumarole::launcher
