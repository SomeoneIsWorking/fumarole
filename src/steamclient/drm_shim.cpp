#include "steamclient/drm_shim.h"

#ifdef _WIN32

#include "launch/launcher_contract.h"

#include <lucent/log.h>

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

// fumarole's CreateInterface, the genuine steamclient's is redirected to (steamclient/exports.cpp).
extern "C" void* CreateInterface(const char* version, int* return_code);

namespace fumarole::steamclient {

namespace {

// Whether this game's HKEY_CURRENT_USER is still its SteamStub view.
std::atomic<bool> steamstub_view{false};

// The game's DRM reads ActiveProcess from the view the launcher made for this process, which
// names the genuine steamclient; every other launch in the prefix keeps reading fumarole's.
void enter_steamstub_view() {
    const std::wstring path =
        std::wstring(launch::kSteamStubViewKeyW) + L"\\" + std::to_wstring(GetCurrentProcessId());
    HKEY view = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &view) != ERROR_SUCCESS) {
        lucent::error("steamclient", "SteamStub shell: the launcher left no ActiveProcess view");
        return;
    }
    const LSTATUS overridden = RegOverridePredefKey(HKEY_CURRENT_USER, view);
    RegCloseKey(view);
    if (overridden != ERROR_SUCCESS) {
        lucent::error("steamclient",
                      "SteamStub shell: cannot enter the ActiveProcess view (error {})",
                      overridden);
        return;
    }
    steamstub_view = true;
    lucent::info("steamclient",
                 "SteamStub shell: HKCU is the game's ActiveProcess view until its DRM calls in");
}

std::wstring environment_value(const wchar_t* name) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) {
        return {};
    }
    std::wstring value(size, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), size));
    return value;
}

// Overwrite the function at `target` with an absolute jump to `destination`: `jmp [rip+0]` then the
// 8-byte address. 14 bytes, clobbering no register; the original is never called, so no trampoline.
bool redirect(void* target, void* destination) {
    std::array<std::uint8_t, 14> patch{0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    std::memcpy(patch.data() + 6, &destination, sizeof destination);
    DWORD old = 0;
    if (VirtualProtect(target, patch.size(), PAGE_EXECUTE_READWRITE, &old) == 0) {
        return false;
    }
    std::memcpy(target, patch.data(), patch.size());
    VirtualProtect(target, patch.size(), old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, patch.size());
    return true;
}

} // namespace

void install_drm_shim() {
    const std::wstring dir = environment_value(launch::kGenuineSteamclientDirVariableW);
    if (dir.empty()) {
        return;
    }
    const wchar_t* name =
        sizeof(void*) == 8 ? launch::kGenuineSteamClient64NameW : launch::kGenuineSteamClientNameW;
    const std::wstring genuine = dir + L"\\" + name;
    // LOAD_WITH_ALTERED_SEARCH_PATH so the loader searches the genuine DLL's own directory for its
    // tier0_s64/vstdlib_s64 imports; a plain LoadLibraryW fails to find them (error 126).
    const HMODULE module = LoadLibraryExW(genuine.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (module == nullptr) {
        lucent::error("steamclient",
                      "SteamStub shell: cannot load the genuine steamclient (error {})",
                      GetLastError());
        return;
    }
    auto* create = reinterpret_cast<void*>(GetProcAddress(module, "CreateInterface"));
    if (create == nullptr) {
        lucent::error("steamclient",
                      "SteamStub shell: the genuine steamclient has no CreateInterface");
        return;
    }
    if (redirect(create, reinterpret_cast<void*>(&CreateInterface))) {
        lucent::info("steamclient",
                     "SteamStub shell: genuine steamclient's CreateInterface -> fumarole");
        enter_steamstub_view();
    } else {
        lucent::error("steamclient",
                      "SteamStub shell: cannot redirect the genuine CreateInterface");
    }
}

void leave_steamstub_view() {
    if (steamstub_view.exchange(false)) {
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        lucent::info("steamclient",
                     "SteamStub shell: the DRM reached fumarole; HKCU is the prefix's again");
    }
}

} // namespace fumarole::steamclient

#else

namespace fumarole::steamclient {
void install_drm_shim() {
}
void leave_steamstub_view() {
}
} // namespace fumarole::steamclient

#endif
