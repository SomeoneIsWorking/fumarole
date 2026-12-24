#include "launcher/dotnet_on_wine.h"

#include "launch/wine_file_marker.h"

#include "launcher/msi_registration.h"
#include "launcher/report.h"
#include "launcher/windows_host.h"

#include <windows.h>

#include <msi.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kWineKey = L"Software\\Wine";
constexpr const wchar_t* kDllOverridesKey = L"Software\\Wine\\DllOverrides";
constexpr const wchar_t* kWineMonoPrefix = L"Wine Mono";
// Steam's run keys for what wine-mono stands in for, as a Proton runner's wine.inf writes them.
constexpr std::array<const wchar_t*, 2> kStandInKeys = {
    L"Software\\Valve\\Steam\\Apps\\CommonRedist\\.NET",
    L"Software\\Valve\\Steam\\Apps\\CommonRedist\\XNA",
};

// What each version since 4.5 registers as `Release`, the lowest of its builds (Microsoft's "How to
// determine which .NET Framework versions are installed").
struct DotnetRelease {
    DotnetVersion version;
    DWORD release;
};
constexpr std::array<DotnetRelease, 11> kReleases = {{
    {{4, 5, 0}, 378389},
    {{4, 5, 1}, 378675},
    {{4, 5, 2}, 379893},
    {{4, 6, 0}, 393295},
    {{4, 6, 1}, 394254},
    {{4, 6, 2}, 394802},
    {{4, 7, 0}, 460798},
    {{4, 7, 1}, 461308},
    {{4, 7, 2}, 461808},
    {{4, 8, 0}, 528040},
    {{4, 8, 1}, 533320},
}};

// The release Microsoft's .NET 4 registered, 0 for 4.0 or none.
DWORD installed_release() {
    DWORD release = 0;
    DWORD size = sizeof release;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full",
                     L"Release", RRF_RT_REG_DWORD, nullptr, &release, &size) != ERROR_SUCCESS) {
        return 0;
    }
    return release;
}

std::wstring windows_dir() {
    std::array<wchar_t, MAX_PATH> buffer{};
    UINT length = GetWindowsDirectoryW(buffer.data(), static_cast<UINT>(buffer.size()));
    return {buffer.data(), length};
}

std::optional<std::wstring> read_string(HKEY root, const wchar_t* key, const wchar_t* name) {
    std::array<wchar_t, 256> buffer{};
    DWORD size = sizeof buffer;
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ, nullptr, buffer.data(), &size) !=
        ERROR_SUCCESS) {
        return std::nullopt;
    }
    return std::wstring(buffer.data());
}

bool write_string(HKEY root, const wchar_t* key, const wchar_t* name, const std::wstring& value) {
    const DWORD bytes = static_cast<DWORD>(value.size() + 1) * static_cast<DWORD>(sizeof(wchar_t));
    return RegSetKeyValueW(root, key, name, REG_SZ, value.c_str(), bytes) == ERROR_SUCCESS;
}

std::vector<std::wstring> wine_mono_products() {
    std::vector<std::wstring> products;
    for (DWORD index = 0;; ++index) {
        std::array<wchar_t, 39> code{};
        if (MsiEnumProductsW(index, code.data()) != ERROR_SUCCESS) {
            break;
        }
        std::array<wchar_t, 256> name{};
        auto length = static_cast<DWORD>(name.size());
        if (MsiGetProductInfoW(code.data(), L"ProductName", name.data(), &length) ==
                ERROR_SUCCESS &&
            std::wstring_view(name.data()).starts_with(kWineMonoPrefix)) {
            products.emplace_back(code.data());
        }
    }
    return products;
}

// Without wine-mono those keys are false: what they name is not installed.
bool forget_stand_ins() {
    for (const wchar_t* key : kStandInKeys) {
        const LSTATUS status = RegDeleteTreeW(HKEY_LOCAL_MACHINE, key);
        if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
            SetLastError(static_cast<DWORD>(status));
            report(std::wstring(L"cannot delete HKLM\\") + key);
            return false;
        }
    }
    return true;
}

// A product whose cached package is gone (an older wine-mono a Proton update left registered) is
// forgotten first, so removing the rest takes the files and keys they share.
bool remove_wine_mono() {
    const std::vector<std::wstring> products = wine_mono_products();
    std::vector<std::wstring> removable;
    for (const std::wstring& product : products) {
        if (has_cached_package(product)) {
            removable.push_back(product);
            continue;
        }
        note(L"forgetting wine-mono product " + product + L": its cached package is gone");
        if (!forget_product(product)) {
            return false;
        }
    }
    MsiSetInternalUI(INSTALLUILEVEL_NONE, nullptr);
    for (const std::wstring& product : removable) {
        // Removing one wine-mono product can remove another (an MSI wine-mono's runtime goes with
        // its support package).
        if (MsiQueryProductStateW(product.c_str()) != INSTALLSTATE_DEFAULT) {
            note(L"wine-mono product " + product + L" already removed with another");
            continue;
        }
        note(L"removing wine-mono product " + product);
        const UINT result =
            MsiConfigureProductExW(product.c_str(), INSTALLLEVEL_DEFAULT, INSTALLSTATE_ABSENT, L"");
        if (result != ERROR_SUCCESS) {
            SetLastError(result);
            report(L"cannot remove wine-mono product " + product);
            return false;
        }
    }
    if (!wine_mono_products().empty()) {
        note(L"wine-mono is still installed after removing its products");
        return false;
    }
    return true;
}

// Wine's mscoree.dll in both system directories: this process's own is `system32`, and the other
// bitness's is reached as `Sysnative` from a 32-bit process and as `syswow64` from a 64-bit one.
bool delete_placeholder_mscoree() {
    const std::wstring windows = windows_dir();
    std::vector<std::wstring> paths = {windows + L"\\system32\\mscoree.dll"};
    if (is_64bit_windows()) {
        paths.push_back(windows + (sizeof(void*) == 8 ? L"\\syswow64" : L"\\Sysnative") +
                        L"\\mscoree.dll");
    }
    for (const std::wstring& path : paths) {
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ||
            !launch::is_wine_file(path)) {
            continue;
        }
        note(L"deleting Wine's placeholder " + path);
        if (DeleteFileW(path.c_str()) == 0) {
            report(L"cannot delete " + path);
            return false;
        }
    }
    return true;
}

} // namespace

std::optional<DotnetVersion> dotnet_version(const std::wstring& hasrunkey) {
    constexpr std::wstring_view kMarker = L"\\CommonRedist\\.NET\\";
    const size_t at = hasrunkey.find(kMarker);
    if (at == std::wstring::npos) {
        return std::nullopt;
    }
    DotnetVersion version;
    if (swscanf_s(hasrunkey.c_str() + at + kMarker.size(), L"%d.%d.%d", &version.major,
                  &version.minor, &version.patch) < 2) {
        return std::nullopt;
    }
    return version;
}

bool lays_mscoree(DotnetVersion version) {
    return version.major < 4 || (version.major == 4 && version.minor == 0);
}

bool microsoft_mscoree_installed() {
    const std::wstring path = windows_dir() + L"\\system32\\mscoree.dll";
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES &&
           !launch::is_wine_file(path);
}

bool dotnet_missing(DotnetVersion version) {
    if (lays_mscoree(version) || !microsoft_mscoree_installed()) {
        return lays_mscoree(version) && !microsoft_mscoree_installed();
    }
    const auto known = std::ranges::find_if(kReleases, [&](const DotnetRelease& release) {
        return release.version.major == version.major && release.version.minor == version.minor &&
               release.version.patch == version.patch;
    });
    return known != kReleases.end() && installed_release() < known->release;
}

bool prepare_for_dotnet() {
    if (!remove_wine_mono() || !forget_stand_ins() || !delete_placeholder_mscoree()) {
        return false;
    }
    if (!write_string(HKEY_CURRENT_USER, kDllOverridesKey, L"mscoree", L"native")) {
        report(L"cannot set mscoree native");
        return false;
    }
    return true;
}

DotnetWindowsScope::DotnetWindowsScope(DotnetVersion version)
    : previous_(read_string(HKEY_CURRENT_USER, kWineKey, L"Version")) {
    const std::wstring windows =
        !lays_mscoree(version) ? L"win7" : (is_64bit_windows() ? L"winxp64" : L"winxp");
    if (!write_string(HKEY_CURRENT_USER, kWineKey, L"Version", windows)) {
        report(L"cannot set the Windows version to " + windows);
    }
}

DotnetWindowsScope::~DotnetWindowsScope() {
    if (previous_) {
        write_string(HKEY_CURRENT_USER, kWineKey, L"Version", *previous_);
    } else {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kWineKey, L"Version");
    }
}

} // namespace fumarole::launcher
