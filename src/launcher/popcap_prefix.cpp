#include "launcher/popcap_prefix.h"

#include "launch/popcap_wrapper.h"
#include "launcher/registry_link.h"
#include "launcher/report.h"

#include <windows.h>

#include <array>
#include <cstdlib>
#include <cwchar>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kLayersKey =
    L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
// compat.cfg wants a screen 1000 pixels high, which Windows scales down for a DPI-unaware program.
constexpr const wchar_t* kDpiAwareLayer = L"~ HIGHDPIAWARE";
// compat.cfg wants an NVIDIA or ATI card. Read by the Wine for Android fork's win32u, and by no
// other Wine; the id is the one DXVK's Direct3D 9 reports for a vendor it hides.
constexpr const wchar_t* kReportedGpuValue = L"ReportedGpu";
constexpr const wchar_t* kReportedGpu = L"1002:73df";
constexpr unsigned long kNvidia = 0x10de;
constexpr unsigned long kAti = 0x1002;

std::wstring widened(const std::string& text) {
    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(),
                        length);
    return wide;
}

// Whether the primary display's GPU is one compat.cfg takes for high resolution.
bool has_accepted_gpu() {
    DISPLAY_DEVICEW device{};
    device.cb = sizeof device;
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0) != 0; ++i) {
        if ((device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) == 0) {
            continue;
        }
        const wchar_t* vendor = std::wcsstr(device.DeviceID, L"VEN_");
        const unsigned long id = vendor == nullptr ? 0 : std::wcstoul(vendor + 4, nullptr, 16);
        return id == kNvidia || id == kAti;
    }
    return false;
}

// Sets the value, or removes it when it is not `wanted`. A value that is not fumarole's stays.
void keep_value(const std::wstring& key, const std::wstring& name, const std::wstring& value,
                bool wanted) {
    std::array<wchar_t, MAX_PATH> current{};
    DWORD size = sizeof current;
    const LONG found = RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str(), RRF_RT_REG_SZ,
                                    nullptr, current.data(), &size);
    LONG error = ERROR_SUCCESS;
    if (wanted && found == ERROR_FILE_NOT_FOUND) {
        error = RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str(), REG_SZ, value.c_str(),
                                static_cast<DWORD>(value.size() + 1) * DWORD{sizeof(wchar_t)});
    } else if (!wanted && found == ERROR_SUCCESS && value == current.data()) {
        error = RegDeleteKeyValueW(HKEY_CURRENT_USER, key.c_str(), name.c_str());
    }
    if (error != ERROR_SUCCESS) {
        SetLastError(static_cast<DWORD>(error));
        report(L"cannot write " + key + L" " + name);
    }
}

} // namespace

void ready_popcap_prefix(const std::wstring& game) {
    const launch::PopcapSettings settings = launch::popcap_settings(game);
    if (settings.processes.empty()) {
        return;
    }
    const bool report_gpu = settings.picks_resolution && !has_accepted_gpu();
    for (const std::string& process : settings.processes) {
        const std::wstring name = widened(process);
        keep_value(kLayersKey, name, kDpiAwareLayer, settings.picks_resolution);
        keep_value(L"Software\\Wine\\AppDefaults\\" + name + L"\\X11 Driver", kReportedGpuValue,
                   kReportedGpu, report_gpu);
    }
    if (settings.picks_resolution && !settings.start_key.empty()) {
        link_registry_key(widened(settings.start_key), widened(settings.kept_key));
    }
}

} // namespace fumarole::launcher
