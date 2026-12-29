#include "steamclient/drm_shim.h"

#ifdef _WIN32

#include "launch/launcher_contract.h"
#include "launch/pe_image.h"
#include "launcher/active_process.h"
#include "steamclient/child_start.h"

#include <lucent/log.h>

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <filesystem>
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
        // No launcher starts the game without one, and it goes once the DRM has called in: the game
        // has loaded this DLL again since.
        lucent::info("steamclient", "SteamStub shell: the DRM has been served already");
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

std::filesystem::path own_program() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

// Overwrite the function at `target` with an absolute jump to `destination` through the address
// that follows it. It clobbers no register; the original is never called, so no trampoline.
bool redirect(void* target, void* destination) {
    // `jmp [address]`: 64-bit code gives the address's distance (0, right behind), 32-bit code
    // the address itself.
    constexpr std::size_t kJump = 6;
    std::array<std::uint8_t, kJump + sizeof(void*)> patch{0xFF, 0x25};
    if constexpr (sizeof(void*) == 4) {
        const auto* behind = static_cast<const std::uint8_t*>(target) + kJump;
        std::memcpy(patch.data() + 2, static_cast<const void*>(&behind), sizeof behind);
    }
    std::memcpy(patch.data() + kJump, static_cast<const void*>(&destination), sizeof destination);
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
    if (!launch::has_steamstub(own_program())) {
        ready_started_programs(dir);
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
        launcher::ActiveProcess().close_steamstub_view(GetCurrentProcessId());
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
