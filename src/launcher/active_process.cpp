#include "launcher/active_process.h"

#include "launch/launcher_contract.h"
#include "launcher/report.h"

#include <tlhelp32.h>

#include <cwchar>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kLockName = L"fumarole-active-process";

class RegistryKey {
  public:
    RegistryKey(const std::wstring& path, DWORD options) {
        if (RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, options,
                            KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key_,
                            nullptr) != ERROR_SUCCESS) {
            key_ = nullptr;
        }
    }
    ~RegistryKey() {
        if (key_ != nullptr) {
            RegCloseKey(key_);
        }
    }
    RegistryKey(const RegistryKey&) = delete;
    RegistryKey& operator=(const RegistryKey&) = delete;

    bool set_string(const wchar_t* name, const std::wstring& value) const {
        const auto bytes = static_cast<DWORD>(value.size() + 1) * DWORD{sizeof(wchar_t)};
        return key_ != nullptr &&
               RegSetValueExW(key_, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                              bytes) == ERROR_SUCCESS;
    }
    bool set_pid(DWORD pid) const {
        return key_ != nullptr &&
               RegSetValueExW(key_, L"pid", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&pid),
                              sizeof pid) == ERROR_SUCCESS;
    }
    DWORD pid() const {
        DWORD pid = 0;
        DWORD size = sizeof pid;
        if (key_ == nullptr ||
            RegQueryValueExW(key_, L"pid", nullptr, nullptr, reinterpret_cast<BYTE*>(&pid),
                             &size) != ERROR_SUCCESS) {
            return 0;
        }
        return pid;
    }

  private:
    HKEY key_ = nullptr;
};

bool write_clients(const RegistryKey& key, const std::wstring& client32,
                   const std::wstring& client64, DWORD pid) {
    return key.set_string(L"SteamClientDll", client32) &&
           key.set_string(L"SteamClientDll64", client64) && key.set_pid(pid);
}

std::wstring view_path(DWORD game_pid) {
    return std::wstring(launch::kSteamStubViewKeyW) + L"\\" + std::to_wstring(game_pid);
}

// Another running fumarole-launch in this prefix, or 0.
DWORD other_launcher() {
    const OwnedHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot.valid()) {
        return 0;
    }
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(snapshot.get(), &entry); more != 0;
         more = Process32NextW(snapshot.get(), &entry)) {
        const bool launcher = _wcsicmp(entry.szExeFile, launch::kLauncherNameW) == 0 ||
                              _wcsicmp(entry.szExeFile, launch::kLauncher64NameW) == 0;
        if (launcher && entry.th32ProcessID != GetCurrentProcessId()) {
            return entry.th32ProcessID;
        }
    }
    return 0;
}

} // namespace

ActiveProcess::ActiveProcess() : lock_(CreateMutexW(nullptr, FALSE, kLockName)) {
    if (lock_.valid()) {
        WaitForSingleObject(lock_.get(), INFINITE);
    }
}

ActiveProcess::~ActiveProcess() {
    if (lock_.valid()) {
        ReleaseMutex(lock_.get());
    }
}

bool ActiveProcess::register_launcher(const std::wstring& launcher_dir) {
    const RegistryKey key(launch::kActiveProcessKeyW, 0);
    if (!write_clients(key, launcher_dir + L"\\" + launch::kSteamClientNameW,
                       launcher_dir + L"\\" + launch::kSteamClient64NameW, GetCurrentProcessId())) {
        report(L"cannot write the ActiveProcess key");
        return false;
    }
    return true;
}

bool ActiveProcess::open_steamstub_view(DWORD game_pid, const std::wstring& genuine_dir) {
    const RegistryKey key(view_path(game_pid) + L"\\" + launch::kActiveProcessKeyW,
                          REG_OPTION_VOLATILE);
    // The "Steam process" stays the live launcher: a game's own launcher may end before the game.
    if (!write_clients(key, genuine_dir + L"\\" + launch::kGenuineSteamClientNameW,
                       genuine_dir + L"\\" + launch::kGenuineSteamClient64NameW,
                       RegistryKey(launch::kActiveProcessKeyW, 0).pid())) {
        report(L"cannot write the SteamStub game's ActiveProcess view");
        return false;
    }
    return true;
}

void ActiveProcess::close_steamstub_view(DWORD game_pid) {
    RegDeleteTreeW(HKEY_CURRENT_USER, view_path(game_pid).c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, view_path(game_pid).c_str());
}

void ActiveProcess::release() {
    const RegistryKey key(launch::kActiveProcessKeyW, 0);
    if (key.pid() == GetCurrentProcessId()) {
        key.set_pid(other_launcher());
    }
}

} // namespace fumarole::launcher
