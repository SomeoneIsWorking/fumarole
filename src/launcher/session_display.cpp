#include "launcher/session_display.h"

#include "launch/launcher_contract.h"
#include "launcher/owned_handle.h"
#include "launcher/report.h"

#include <windows.h>

#include <string>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kLockName = L"fumarole-session-display";
constexpr const wchar_t* kDisplayValue = L"Display";

std::wstring own_display() {
    const DWORD size = GetEnvironmentVariableW(L"DISPLAY", nullptr, 0);
    if (size == 0) {
        return {};
    }
    std::wstring value(size, L'\0');
    value.resize(GetEnvironmentVariableW(L"DISPLAY", value.data(), size));
    return value;
}

class SessionKey {
  public:
    SessionKey() {
        if (RegCreateKeyExW(HKEY_CURRENT_USER, launch::kSessionKeyW, 0, nullptr,
                            REG_OPTION_VOLATILE, KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key_,
                            nullptr) != ERROR_SUCCESS) {
            key_ = nullptr;
        }
    }
    ~SessionKey() {
        if (key_ != nullptr) {
            RegCloseKey(key_);
        }
    }
    SessionKey(const SessionKey&) = delete;
    SessionKey& operator=(const SessionKey&) = delete;

    bool valid() const {
        return key_ != nullptr;
    }
    // False when no display is recorded yet.
    bool read(std::wstring& display) const {
        wchar_t value[256] = {};
        DWORD size = sizeof value - sizeof(wchar_t);
        DWORD type = 0;
        if (RegQueryValueExW(key_, kDisplayValue, nullptr, &type, reinterpret_cast<BYTE*>(value),
                             &size) != ERROR_SUCCESS ||
            type != REG_SZ) {
            return false;
        }
        display = value;
        return true;
    }
    bool write(const std::wstring& display) const {
        const auto bytes = static_cast<DWORD>((display.size() + 1) * sizeof(wchar_t));
        return RegSetValueExW(key_, kDisplayValue, 0, REG_SZ,
                              reinterpret_cast<const BYTE*>(display.c_str()),
                              bytes) == ERROR_SUCCESS;
    }

  private:
    HKEY key_ = nullptr;
};

} // namespace

bool join_session_display() {
    const OwnedHandle lock(CreateMutexW(nullptr, FALSE, kLockName));
    if (!lock.valid() || WaitForSingleObject(lock.get(), INFINITE) == WAIT_FAILED) {
        report(L"cannot take the session display lock");
        return false;
    }
    const std::wstring display = own_display();
    const SessionKey key;
    bool joined = key.valid();
    if (!joined) {
        report(L"cannot open the session key");
    } else if (std::wstring session; key.read(session)) {
        joined = session == display;
        if (!joined) {
            note(L"this prefix's Wine session runs on display " + session +
                 L"; a game on display " + display + L" cannot join it");
        }
    } else if (!key.write(display)) {
        report(L"cannot record the session's display");
        joined = false;
    }
    ReleaseMutex(lock.get());
    return joined;
}

} // namespace fumarole::launcher
