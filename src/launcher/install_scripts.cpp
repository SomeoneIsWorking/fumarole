#include "launcher/install_scripts.h"

#include "kv/key_values.h"
#include "launch/launcher_contract.h"
#include "launch/pe_image.h"
#include "launcher/dotnet_on_wine.h"
#include "launcher/installer_status.h"
#include "launcher/report.h"
#include "launcher/windows_host.h"

#include <windows.h>

#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launcher {

namespace {

constexpr std::wstring_view kInstallDirToken = L"%INSTALLDIR%";

std::wstring widen(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int size =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size);
    return out;
}

std::wstring replace_all(std::wstring text, std::wstring_view token, const std::wstring& value) {
    for (size_t at = text.find(token); at != std::wstring::npos;
         at = text.find(token, at + value.size())) {
        text.replace(at, token.size(), value);
    }
    return text;
}

bool ends_with_ascii_ci(std::wstring_view text, std::wstring_view suffix) {
    if (text.size() < suffix.size()) {
        return false;
    }
    return CompareStringOrdinal(text.data() + text.size() - suffix.size(),
                                static_cast<int>(suffix.size()), suffix.data(),
                                static_cast<int>(suffix.size()), TRUE) == CSTR_EQUAL;
}

// A `hasrunkey` value, `HKEY_LOCAL_MACHINE\Software\...`, as a root and subkey.
struct RegistryKey {
    HKEY root = nullptr;
    std::wstring path;
};

std::optional<RegistryKey> parse_key(const std::wstring& text) {
    const size_t slash = text.find(L'\\');
    if (slash == std::wstring::npos) {
        return std::nullopt;
    }
    const std::wstring_view root(text.data(), slash);
    RegistryKey key{nullptr, text.substr(slash + 1)};
    if (root == L"HKEY_LOCAL_MACHINE") {
        key.root = HKEY_LOCAL_MACHINE;
    } else if (root == L"HKEY_CURRENT_USER") {
        key.root = HKEY_CURRENT_USER;
    } else {
        return std::nullopt;
    }
    return key;
}

bool key_exists(const RegistryKey& key) {
    HKEY opened = nullptr;
    if (RegOpenKeyExW(key.root, key.path.c_str(), 0, KEY_READ, &opened) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(opened);
    return true;
}

bool create_key(const RegistryKey& key) {
    HKEY created = nullptr;
    if (RegCreateKeyExW(key.root, key.path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &created,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(created);
    return true;
}

// The entry's `requirement_os`: `is64bitwindows` and `ostype`, the one Windows it is for.
bool requirements_met(const kv::Node& entry) {
    const std::string_view wants_64bit = entry.text("requirement_os/is64bitwindows");
    const std::string_view os_type = entry.text("requirement_os/ostype");
    return (wants_64bit.empty() || (wants_64bit == "1") == is_64bit_windows()) &&
           (os_type.empty() || widen(os_type) == windows_name());
}

// Disables mscoree while DirectX's DXSETUP runs, so it skips its legacy Managed DirectX 1.1
// component, as it does on a machine without .NET. MDX 1.1 cannot load on the .NET 4 this prefix
// may carry (LoadLibraryShim fails 0x80131700), and dsetup32 makes that fatal (exit -9); no
// supported game uses MDX. Wine reads a DLL override from the Unix environment or this registry
// key, not from a Win32 SetEnvironmentVariable a child would inherit, so the override goes through
// `HKCU\Software\Wine\DllOverrides`, restored exactly when DXSETUP exits.
class ManagedDirectXOff {
  public:
    explicit ManagedDirectXOff(bool active) : active_(active) {
        if (!active_) {
            return;
        }
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kOverridesKey, 0, nullptr, 0,
                            KEY_READ | KEY_SET_VALUE, nullptr, &key_, nullptr) != ERROR_SUCCESS) {
            key_ = nullptr;
            return;
        }
        wchar_t buffer[256];
        DWORD bytes = sizeof buffer;
        DWORD type = 0;
        if (RegQueryValueExW(key_, kValue, nullptr, &type, reinterpret_cast<BYTE*>(buffer),
                             &bytes) == ERROR_SUCCESS &&
            type == REG_SZ) {
            had_value_ = true;
            previous_.assign(buffer, bytes / sizeof(wchar_t));
        }
        const wchar_t disabled = L'\0';
        RegSetValueExW(key_, kValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(&disabled),
                       sizeof disabled);
    }
    ~ManagedDirectXOff() {
        if (key_ == nullptr) {
            return;
        }
        if (had_value_) {
            RegSetValueExW(key_, kValue, 0, REG_SZ,
                           reinterpret_cast<const BYTE*>(previous_.c_str()),
                           static_cast<DWORD>((previous_.size() + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(key_, kValue);
        }
        RegCloseKey(key_);
    }
    ManagedDirectXOff(const ManagedDirectXOff&) = delete;
    ManagedDirectXOff& operator=(const ManagedDirectXOff&) = delete;

  private:
    static constexpr const wchar_t* kOverridesKey = L"Software\\Wine\\DllOverrides";
    static constexpr const wchar_t* kValue = L"mscoree";
    bool active_;
    HKEY key_ = nullptr;
    bool had_value_ = false;
    std::wstring previous_;
};

bool run_process(const std::wstring& program, const std::wstring& arguments) {
    std::wstring line = L"\"" + program + L"\"";
    if (ends_with_ascii_ci(program, L".cmd") || ends_with_ascii_ci(program, L".bat")) {
        line = L"cmd.exe /c \"" + line + (arguments.empty() ? L"" : L" " + arguments) + L"\"";
    } else if (!arguments.empty()) {
        line += L" " + arguments;
    }
    note(L"running " + line);
    const ManagedDirectXOff managed_directx_off(running_on_wine() &&
                                                ends_with_ascii_ci(program, L"DXSETUP.exe"));
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    // A script's cmd.exe would open a console window, a black box where the game is awaited.
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                       nullptr, &startup, &process) == 0) {
        report(L"cannot start " + program);
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (!left_installed(code)) {
        note(program + L" failed with exit code " + std::to_wstring(code));
        return false;
    }
    if (code != 0) {
        note(program + L" is installed, with exit code " + std::to_wstring(code));
    }
    return true;
}

bool run_entry(const kv::Node& entry, const std::wstring& install_dir) {
    const std::optional<DotnetVersion> dotnet =
        running_on_wine() ? dotnet_version(widen(entry.text("hasrunkey"))) : std::nullopt;
    if (dotnet && lays_mscoree(*dotnet) && !prepare_for_dotnet()) {
        return false;
    }
    std::optional<DotnetWindowsScope> dotnet_windows;
    if (dotnet) {
        dotnet_windows.emplace(*dotnet);
    }
    for (int step = 1;; ++step) {
        const std::string number = std::to_string(step);
        const std::string_view process = entry.text("process " + number);
        if (process.empty()) {
            break;
        }
        const std::wstring program = replace_all(widen(process), kInstallDirToken, install_dir);
        const std::wstring arguments =
            replace_all(widen(entry.text("command " + number)), kInstallDirToken, install_dir);
        if (!run_process(program, arguments)) {
            return false;
        }
    }
    if (dotnet && lays_mscoree(*dotnet) && !microsoft_mscoree_installed()) {
        note(L"the .NET installer finished but Microsoft's mscoree.dll is not in place");
        return false;
    }
    return true;
}

bool run_script(const std::wstring& script, const std::wstring& install_dir,
                bool game_uses_dotnet) {
    std::ifstream file(script, std::ios::binary);
    if (!file) {
        report(L"cannot read " + script);
        return false;
    }
    std::ostringstream text;
    text << file.rdbuf();
    const kv::Node root = kv::parse_text(text.str());
    const kv::Node* entries = root.path("installscript/Run Process");
    if (entries == nullptr) {
        return true;
    }
    // Entries may share a key (vcredist's x86 and x64): which run is decided before any does.
    std::vector<std::pair<const kv::Node*, std::optional<RegistryKey>>> pending;
    for (const kv::Node& entry : entries->children) {
        const std::wstring hasrunkey = widen(entry.text("hasrunkey"));
        std::optional<RegistryKey> key = parse_key(hasrunkey);
        const std::optional<DotnetVersion> dotnet = dotnet_version(hasrunkey);
        // Proton's wine.inf writes the .NET keys for wine-mono; Microsoft's runtime is what counts.
        const bool runtime_missing =
            dotnet && lays_mscoree(*dotnet) && running_on_wine() && !microsoft_mscoree_installed();
        const bool done = key && key_exists(*key) && !runtime_missing;
        if (dotnet && running_on_wine() && !game_uses_dotnet) {
            note(L"install script " + script + L": " + widen(entry.key) +
                 L" skipped; the game is not a .NET program");
            continue;
        }
        if (requirements_met(entry) && !done) {
            pending.emplace_back(&entry, std::move(key));
        }
    }
    for (const auto& [entry, key] : pending) {
        note(L"install script " + script + L": " + widen(entry->key));
        if (!run_entry(*entry, install_dir)) {
            return false;
        }
    }
    for (const auto& [entry, key] : pending) {
        if (key && !create_key(*key)) {
            report(L"cannot create " + widen(entry->text("hasrunkey")));
            return false;
        }
    }
    return true;
}

// The .NET shim offers to install a runtime a program asks for and lacks (DXSETUP's Managed DirectX
// asks for 1.1) in a dialog no one sees during an unattended install; without it the call fails.
class ShimDialogsOff {
  public:
    ShimDialogsOff() {
        SetEnvironmentVariableW(kNoGuiFromShim, L"1");
    }
    ~ShimDialogsOff() {
        SetEnvironmentVariableW(kNoGuiFromShim, nullptr);
    }
    ShimDialogsOff(const ShimDialogsOff&) = delete;
    ShimDialogsOff& operator=(const ShimDialogsOff&) = delete;

  private:
    static constexpr const wchar_t* kNoGuiFromShim = L"COMPlus_NoGuiFromShim";
};

} // namespace

bool run_install_scripts(const std::wstring& spec, const std::wstring& game) {
    std::vector<std::wstring> fields;
    for (size_t start = 0;;) {
        const size_t end = spec.find(launch::kInstallScriptsSeparator, start);
        fields.push_back(spec.substr(start, end - start));
        if (end == std::wstring::npos) {
            break;
        }
        start = end + 1;
    }
    if (fields.size() % 2 != 0) {
        note(L"malformed install scripts list");
        return false;
    }
    const ShimDialogsOff shim_dialogs_off;
    const bool game_uses_dotnet = launch::is_dotnet_program(game);
    for (size_t i = 0; i < fields.size(); i += 2) {
        if (!run_script(fields[i], fields[i + 1], game_uses_dotnet)) {
            return false;
        }
    }
    return true;
}

} // namespace fumarole::launcher
