#include "launcher/registry_link.h"

#include "launcher/report.h"

#include <windows.h>

#include <winternl.h>

#include <array>
#include <cstdint>
#include <cwchar>
#include <utility>
#include <vector>

extern "C" {
NTSTATUS NTAPI NtQueryKey(HANDLE key, int info_class, void* info, ULONG size, ULONG* needed);
NTSTATUS NTAPI NtDeleteKey(HANDLE key);
}

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kLinkValue = L"SymbolicLinkValue";
constexpr int kKeyNameInformation = 3;
constexpr DWORD kMaxKeyName = 256;
constexpr DWORD kMaxValueName = 16384;
constexpr std::size_t kMaxPathName = 4096;

class Key {
  public:
    Key() = default;
    ~Key() {
        if (key_ != nullptr) {
            RegCloseKey(key_);
        }
    }
    Key(const Key&) = delete;
    Key& operator=(const Key&) = delete;

    LONG open(HKEY parent, const wchar_t* name, DWORD options, REGSAM access) {
        return RegOpenKeyExW(parent, name, options, access, &key_);
    }
    LONG create(HKEY parent, const wchar_t* name, DWORD options) {
        return RegCreateKeyExW(parent, name, 0, nullptr, options, KEY_ALL_ACCESS, nullptr, &key_,
                               nullptr);
    }
    HKEY get() const {
        return key_;
    }

  private:
    HKEY key_ = nullptr;
};

enum class LinkState : std::uint8_t { None, ToTarget, Elsewhere };

LONG end_of_list(LONG error) {
    return error == ERROR_NO_MORE_ITEMS ? ERROR_SUCCESS : error;
}

LONG merge_values(HKEY from, HKEY to) {
    std::vector<wchar_t> name(kMaxValueName);
    for (DWORD i = 0;; ++i) {
        DWORD length = kMaxValueName;
        DWORD type = 0;
        DWORD size = 0;
        if (const LONG error =
                RegEnumValueW(from, i, name.data(), &length, nullptr, &type, nullptr, &size);
            error != ERROR_SUCCESS) {
            return end_of_list(error);
        }
        if (RegQueryValueExW(to, name.data(), nullptr, nullptr, nullptr, nullptr) !=
            ERROR_FILE_NOT_FOUND) {
            continue;
        }
        std::vector<BYTE> data(size + 1);
        LONG error = RegQueryValueExW(from, name.data(), nullptr, &type, data.data(), &size);
        if (error == ERROR_SUCCESS) {
            error = RegSetValueExW(to, name.data(), 0, type, data.data(), size);
        }
        if (error != ERROR_SUCCESS) {
            return error;
        }
    }
}

LONG merge_key(HKEY from, HKEY to) {
    if (const LONG error = merge_values(from, to); error != ERROR_SUCCESS) {
        return error;
    }
    for (DWORD i = 0;; ++i) {
        std::array<wchar_t, kMaxKeyName> name{};
        DWORD length = kMaxKeyName;
        LONG error =
            RegEnumKeyExW(from, i, name.data(), &length, nullptr, nullptr, nullptr, nullptr);
        if (error != ERROR_SUCCESS) {
            return end_of_list(error);
        }
        Key from_child;
        Key to_child;
        error = from_child.open(from, name.data(), 0, KEY_READ);
        if (error == ERROR_SUCCESS) {
            error = to_child.create(to, name.data(), 0);
        }
        if (error == ERROR_SUCCESS) {
            error = merge_key(from_child.get(), to_child.get());
        }
        if (error != ERROR_SUCCESS) {
            return error;
        }
    }
}

// The key's full path in the registry, which is what a link holds.
std::wstring full_path(HKEY key) {
    struct {
        ULONG length;
        std::array<wchar_t, kMaxPathName> name;
    } info{};
    ULONG needed = 0;
    if (const NTSTATUS status = NtQueryKey(key, kKeyNameInformation, &info, sizeof info, &needed);
        status != 0) {
        SetLastError(RtlNtStatusToDosError(status));
        return {};
    }
    return {info.name.data(), info.length / sizeof(wchar_t)};
}

LinkState link_state(const std::wstring& key, const std::wstring& path) {
    Key link;
    if (link.open(HKEY_CURRENT_USER, key.c_str(), REG_OPTION_OPEN_LINK, KEY_READ) !=
        ERROR_SUCCESS) {
        return LinkState::None;
    }
    std::array<wchar_t, kMaxPathName> current{};
    DWORD type = 0;
    DWORD size = sizeof current;
    if (RegQueryValueExW(link.get(), kLinkValue, nullptr, &type,
                         reinterpret_cast<BYTE*>(current.data()), &size) != ERROR_SUCCESS ||
        type != REG_LINK) {
        return LinkState::None;
    }
    const bool same = size == path.size() * sizeof(wchar_t) &&
                      _wcsnicmp(current.data(), path.data(), path.size()) == 0;
    return same ? LinkState::ToTarget : LinkState::Elsewhere;
}

LONG create_link(const std::wstring& key, const std::wstring& path) {
    Key link;
    if (const LONG error = link.create(HKEY_CURRENT_USER, key.c_str(), REG_OPTION_CREATE_LINK);
        error != ERROR_SUCCESS) {
        return error;
    }
    const LONG error = RegSetValueExW(link.get(), kLinkValue, 0, REG_LINK,
                                      reinterpret_cast<const BYTE*>(path.data()),
                                      static_cast<DWORD>(path.size()) * DWORD{sizeof(wchar_t)});
    if (error != ERROR_SUCCESS) {
        NtDeleteKey(link.get()); // a link without a target would hide the key from the game
    }
    return error;
}

bool failed(const std::wstring& what, LONG error) {
    SetLastError(static_cast<DWORD>(error));
    report(what);
    return false;
}

} // namespace

bool link_registry_key(const std::wstring& key, const std::wstring& target) {
    Key kept;
    if (const LONG error = kept.create(HKEY_CURRENT_USER, target.c_str(), 0);
        error != ERROR_SUCCESS) {
        return failed(L"cannot open " + target, error);
    }
    const std::wstring path = full_path(kept.get());
    if (path.empty()) {
        report(L"cannot read the path of " + target);
        return false;
    }
    switch (link_state(key, path)) {
    case LinkState::ToTarget:
        return true;
    case LinkState::Elsewhere:
        return failed(key + L" links elsewhere", ERROR_ALREADY_EXISTS);
    case LinkState::None:
        break;
    }
    Key plain;
    LONG error = plain.open(HKEY_CURRENT_USER, key.c_str(), 0, KEY_READ);
    if (error == ERROR_SUCCESS) {
        error = merge_key(plain.get(), kept.get());
        if (error == ERROR_SUCCESS) {
            error = RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str());
        }
    } else if (error == ERROR_FILE_NOT_FOUND) {
        error = ERROR_SUCCESS;
    }
    if (error == ERROR_SUCCESS) {
        error = create_link(key, path);
    }
    return error == ERROR_SUCCESS || failed(L"cannot link " + key + L" to " + target, error);
}

} // namespace fumarole::launcher
