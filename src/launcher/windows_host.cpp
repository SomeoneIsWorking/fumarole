#include "launcher/windows_host.h"

#include <windows.h>

#include <winternl.h>

namespace fumarole::launcher {

bool running_on_wine() {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll != nullptr && GetProcAddress(ntdll, "wine_get_version") != nullptr;
}

bool is_64bit_windows() {
    // Only a 32-bit process on 64-bit Windows runs under WOW64.
    if constexpr (sizeof(void*) == 8) {
        return true;
    }
    BOOL wow64 = FALSE;
    return IsWow64Process(GetCurrentProcess(), &wow64) != 0 && wow64 != FALSE;
}

std::wstring windows_name() {
    // RtlGetVersion, unlike GetVersionEx, reports the version without the manifest's compatibility.
    using RtlGetVersionFunction = LONG(WINAPI*)(OSVERSIONINFOW*);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto rtl_get_version =
        reinterpret_cast<RtlGetVersionFunction>(GetProcAddress(ntdll, "RtlGetVersion"));
    OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof version;
    if (rtl_get_version == nullptr || rtl_get_version(&version) != 0) {
        return {};
    }
    const DWORD major = version.dwMajorVersion;
    const DWORD minor = version.dwMinorVersion;
    if (major == 5 && minor >= 1) {
        return L"Windows XP";
    }
    if (major == 6 && minor == 0) {
        return L"Windows Vista";
    }
    if (major == 6 && minor == 1) {
        return L"Windows 7";
    }
    if (major == 6 && minor == 2) {
        return L"Windows 8";
    }
    if (major == 6 && minor == 3) {
        return L"Windows 8.1";
    }
    if (major == 10) {
        return L"Windows 10";
    }
    return {};
}

} // namespace fumarole::launcher
