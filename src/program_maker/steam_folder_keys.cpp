#include "program_maker/steam_folder_keys.h"

#include "launch/launcher_contract.h"
#include "launcher/registry_string.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <optional>
#include <utility>

namespace fumarole::program_maker {

namespace {

constexpr const wchar_t* kUserFolder = L"SteamPath";
// Where Wine and Proton prefixes say Steam is.
constexpr const wchar_t* kUsualFolder = L"C:\\Program Files (x86)\\Steam";
constexpr DWORD kLongestValueName = 16384;

DWORD number_in(const std::wstring& key, const wchar_t* name) {
    DWORD number = 0;
    DWORD size = sizeof number;
    RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_DWORD, nullptr, &number, &size);
    return number;
}

// Undoes what an earlier run that was killed left behind.
void forget_own(const std::wstring& folder) {
    if (launcher::read_registry_string(HKEY_CURRENT_USER, launch::kSteamKeyW, kUserFolder) ==
        folder) {
        launcher::write_registry_string(HKEY_CURRENT_USER, launch::kSteamKeyW, kUserFolder,
                                        kUsualFolder);
    }
}

} // namespace

SteamFolderKeys::Key SteamFolderKeys::read(HKEY root, const std::wstring& path) {
    Key saved{root, path, false, {}};
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return saved;
    }
    saved.existed = true;
    std::vector<wchar_t> name(kLongestValueName);
    for (DWORD index = 0;; ++index) {
        auto length = static_cast<DWORD>(name.size());
        Value value;
        DWORD size = 0;
        if (RegEnumValueW(key, index, name.data(), &length, nullptr, &value.type, nullptr, &size) !=
            ERROR_SUCCESS) {
            break;
        }
        value.name.assign(name.data(), length);
        value.data.resize(size);
        if (RegQueryValueExW(key, value.name.c_str(), nullptr, nullptr, value.data.data(), &size) ==
            ERROR_SUCCESS) {
            saved.values.push_back(std::move(value));
        }
    }
    RegCloseKey(key);
    return saved;
}

void SteamFolderKeys::put_back(const Key& saved) {
    if (!saved.existed) {
        RegDeleteTreeW(saved.root, saved.path.c_str());
        RegDeleteKeyW(saved.root, saved.path.c_str());
        return;
    }
    HKEY key = nullptr;
    if (RegOpenKeyExW(saved.root, saved.path.c_str(), 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    for (const Value& now : read(saved.root, saved.path).values) {
        if (std::ranges::find(saved.values, now.name, &Value::name) == saved.values.end()) {
            RegDeleteValueW(key, now.name.c_str());
        }
    }
    for (const Value& value : saved.values) {
        RegSetValueExW(key, value.name.c_str(), 0, value.type, value.data.data(),
                       static_cast<DWORD>(value.data.size()));
    }
    RegCloseKey(key);
}

SteamFolderKeys::SteamFolderKeys(const std::wstring& folder, std::uint32_t app_id) {
    forget_own(folder);
    // Not put back: the programs made here, one of which may be running, look for their folders
    // there.
    launcher::write_registry_string(HKEY_LOCAL_MACHINE, launch::kSteamKeyW, launch::kInstallPathW,
                                    folder);
    // The app's key before Steam's own, so that a key made here goes with its parent.
    keys_ = {read(HKEY_CURRENT_USER,
                  std::wstring(launch::kSteamKeyW) + L"\\Apps\\" + std::to_wstring(app_id)),
             read(HKEY_CURRENT_USER, launch::kSteamKeyW),
             read(HKEY_LOCAL_MACHINE, launch::kSteamKeyW)};
    active_process_ = read(HKEY_CURRENT_USER, launch::kActiveProcessKeyW);
    launcher::write_registry_string(HKEY_CURRENT_USER, launch::kSteamKeyW, kUserFolder, folder);
}

SteamFolderKeys::~SteamFolderKeys() {
    try {
        put_all_back();
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "the registry was not put back: %s\n", failure.what());
    }
}

void SteamFolderKeys::put_all_back() const {
    // A game started meanwhile has written the key for itself, and keeps it.
    if (const DWORD pid = number_in(launch::kActiveProcessKeyW, L"pid");
        pid == 0 || pid == GetCurrentProcessId()) {
        put_back(active_process_);
    }
    for (const Key& key : keys_) {
        put_back(key);
    }
}

} // namespace fumarole::program_maker
