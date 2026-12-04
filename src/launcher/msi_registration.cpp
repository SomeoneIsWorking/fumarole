#include "launcher/msi_registration.h"

#include "launcher/report.h"

#include <windows.h>

#include <msi.h>

#include <array>
#include <string>
#include <vector>

namespace fumarole::launcher {

namespace {

// Windows Installer keeps its registration in the 64-bit view of a 64-bit system.
constexpr REGSAM kView = KEY_WOW64_64KEY;
constexpr const wchar_t* kClassesInstaller = L"Software\\Classes\\Installer";
constexpr const wchar_t* kMachineUserData =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Installer\\UserData\\S-1-5-18";
constexpr const wchar_t* kUninstall = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";

// The registry spelling of a GUID: `{0591009C-75D7-5F33-B5DF-4F47111155EC}` is
// `C90019507D5733F55BFDF474111155CE` (each field reversed, each later byte's nibbles swapped).
std::wstring packed_guid(const std::wstring& guid) {
    std::wstring hex;
    for (wchar_t c : guid) {
        if (c != L'{' && c != L'}' && c != L'-') {
            hex.push_back(c);
        }
    }
    if (hex.size() != 32) {
        return {};
    }
    std::wstring out(hex.rbegin() + 24, hex.rend());
    out.append(hex.rbegin() + 20, hex.rbegin() + 24);
    out.append(hex.rbegin() + 16, hex.rbegin() + 20);
    for (size_t i = 16; i < 32; i += 2) {
        out.push_back(hex[i + 1]);
        out.push_back(hex[i]);
    }
    return out;
}

bool succeeded_or_absent(LSTATUS status, const std::wstring& what) {
    if (status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND) {
        return true;
    }
    SetLastError(static_cast<DWORD>(status));
    report(L"cannot delete " + what);
    return false;
}

bool delete_tree(const std::wstring& parent, const std::wstring& name, REGSAM view) {
    HKEY key = nullptr;
    const std::wstring path = parent + L"\\" + name;
    LSTATUS status =
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_ALL_ACCESS | view, &key);
    if (status == ERROR_SUCCESS) {
        status = RegDeleteTreeW(key, nullptr);
        RegCloseKey(key);
        if (status == ERROR_SUCCESS) {
            status = RegDeleteKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), view, 0);
        }
    }
    return succeeded_or_absent(status, L"HKLM\\" + path);
}

std::vector<std::wstring> subkeys(HKEY key) {
    std::vector<std::wstring> names;
    for (DWORD index = 0;; ++index) {
        std::array<wchar_t, 256> name{};
        auto length = static_cast<DWORD>(name.size());
        if (RegEnumKeyExW(key, index, name.data(), &length, nullptr, nullptr, nullptr, nullptr) !=
            ERROR_SUCCESS) {
            return names;
        }
        names.emplace_back(name.data(), length);
    }
}

// Deletes the value `name` from every subkey of `parent`, and a subkey left with no values.
bool delete_value_below(const std::wstring& parent, const std::wstring& name) {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, parent.c_str(), 0, KEY_READ | kView, &root) !=
        ERROR_SUCCESS) {
        return true;
    }
    const std::vector<std::wstring> names = subkeys(root);
    RegCloseKey(root);
    for (const std::wstring& subkey : names) {
        std::wstring path = parent;
        path.append(L"\\").append(subkey);
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_READ | KEY_SET_VALUE | kView,
                          &key) != ERROR_SUCCESS) {
            continue;
        }
        const LSTATUS status = RegDeleteValueW(key, name.c_str());
        DWORD values = 0;
        DWORD children = 0;
        RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &children, nullptr, nullptr, &values,
                         nullptr, nullptr, nullptr, nullptr);
        RegCloseKey(key);
        std::wstring what = L"HKLM\\";
        what.append(path).append(L" ").append(name);
        if (!succeeded_or_absent(status, what)) {
            return false;
        }
        if (status == ERROR_SUCCESS && values == 0 && children == 0) {
            RegDeleteKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), kView, 0);
        }
    }
    return true;
}

} // namespace

bool has_cached_package(const std::wstring& product_code) {
    std::array<wchar_t, MAX_PATH> path{};
    auto length = static_cast<DWORD>(path.size());
    return MsiGetProductInfoW(product_code.c_str(), L"LocalPackage", path.data(), &length) ==
               ERROR_SUCCESS &&
           GetFileAttributesW(path.data()) != INVALID_FILE_ATTRIBUTES;
}

bool forget_product(const std::wstring& product_code) {
    const std::wstring packed = packed_guid(product_code);
    if (packed.empty()) {
        note(L"not a product code: " + product_code);
        return false;
    }
    const std::wstring classes = kClassesInstaller;
    const std::wstring user_data = kMachineUserData;
    return delete_value_below(user_data + L"\\Components", packed) &&
           delete_value_below(classes + L"\\UpgradeCodes", packed) &&
           delete_tree(classes + L"\\Products", packed, kView) &&
           delete_tree(classes + L"\\Features", packed, kView) &&
           delete_tree(user_data + L"\\Products", packed, kView) &&
           delete_tree(kUninstall, product_code, KEY_WOW64_64KEY) &&
           delete_tree(kUninstall, product_code, KEY_WOW64_32KEY);
}

} // namespace fumarole::launcher
