// fumarole-launch.exe <game.exe> [arguments]: runs a Windows game with fumarole's steamclient.
//
// A game's steam_api loads the steamclient named in HKCU\Software\Valve\Steam\ActiveProcess
// (SteamClientDll, SteamClientDll64) only while the process with the key's `pid` is running. This
// launcher is that process: it points the key at the steamclient DLLs beside it, starts the game
// and waits for it.
#include "launch/launcher_contract.h"
#include "launcher/install_scripts.h"
#include "launcher/process_inject.h"
#include "launcher/report.h"

#include <windows.h>

#include <shellapi.h>

#include <cstdio>
#include <string>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kActiveProcessKey = L"Software\\Valve\\Steam\\ActiveProcess";

std::wstring directory_of(const std::wstring& path) {
    std::size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

std::wstring own_directory() {
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length);
    return directory_of(path);
}

bool set_string(HKEY key, const wchar_t* name, const std::wstring& value) {
    std::size_t size = (value.size() + 1) * sizeof(wchar_t);
    auto bytes = static_cast<DWORD>(size);
    return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                          bytes) == ERROR_SUCCESS;
}

bool set_pid(HKEY key, DWORD pid) {
    return RegSetValueExW(key, L"pid", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&pid),
                          sizeof pid) == ERROR_SUCCESS;
}

// The variable's value; empty when it is unset.
std::wstring environment_value(const wchar_t* name) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) {
        return {};
    }
    std::wstring value(size, L'\0');
    value.resize(GetEnvironmentVariableW(name, value.data(), size));
    return value;
}

// The rest of the command line after the launcher's own name, as Windows quoted it.
std::wstring arguments_after_launcher() {
    const wchar_t* line = GetCommandLineW();
    bool quoted = false;
    while (*line != L'\0' && (quoted || (*line != L' ' && *line != L'\t'))) {
        if (*line == L'"') {
            quoted = !quoted;
        }
        ++line;
    }
    while (*line == L' ' || *line == L'\t') {
        ++line;
    }
    return line;
}

int run() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr || argc < 2) {
        std::fwprintf(stderr, L"usage: fumarole-launch <game.exe> [arguments]\n");
        return 2;
    }
    std::wstring game = argv[1];
    LocalFree(static_cast<HLOCAL>(static_cast<void*>(argv)));

    // The game's redistributables first, as Steam runs them before a game starts.
    if (const std::wstring scripts = environment_value(launch::kInstallScriptsVariableW);
        !scripts.empty()) {
        const std::wstring game_executable = environment_value(launch::kGameVariableW);
        if (game_executable.empty()) {
            note(L"the host named no game for its install scripts");
            return 1;
        }
        if (!run_install_scripts(scripts, game_executable)) {
            note(L"a redistributable did not install; not starting the game");
            return 1;
        }
    }

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kActiveProcessKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        report(L"cannot open the ActiveProcess key");
        return 1;
    }
    std::wstring here = own_directory();
    // SteamStub shell mode: a strong-mode game's DRM verifies the steamclient it loads is Valve's
    // own signed binary, so ActiveProcess points at the genuine steamclient in this directory and
    // fumarole's steamclient is injected into the game to redirect the genuine CreateInterface
    // (docs/plans/steamstub-signed-shell.md). Otherwise ActiveProcess points at fumarole's own.
    const std::wstring genuine = environment_value(launch::kGenuineSteamclientDirVariableW);
    const bool shell = !genuine.empty();
    const std::wstring client32 =
        shell ? genuine + L"\\" + launch::kGenuineSteamClientNameW : here + L"\\" + launch::kSteamClientNameW;
    const std::wstring client64 =
        shell ? genuine + L"\\" + launch::kGenuineSteamClient64NameW : here + L"\\" + launch::kSteamClient64NameW;
    bool registered = set_string(key, L"SteamClientDll", client32) &&
                      set_string(key, L"SteamClientDll64", client64) &&
                      set_pid(key, GetCurrentProcessId());
    if (!registered) {
        report(L"cannot write the ActiveProcess key");
        RegCloseKey(key);
        return 1;
    }

    // A Steam2 game loads steam.dll by name, which Windows looks for along PATH: this
    // directory's copy (the 32-bit steamclient, with the Steam2 exports) comes first.
    std::wstring path = here;
    if (const std::wstring inherited = environment_value(L"PATH"); !inherited.empty()) {
        path += L";" + inherited;
    }
    SetEnvironmentVariableW(L"PATH", path.c_str());

    std::wstring command = arguments_after_launcher();
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    // Shell mode starts the game suspended to inject fumarole's steamclient before the DRM runs.
    const DWORD flags = shell ? CREATE_SUSPENDED : 0;
    if (CreateProcessW(game.c_str(), command.data(), nullptr, nullptr, TRUE, flags, nullptr,
                       nullptr, &startup, &process) == 0) {
        report(L"cannot start the game");
        set_pid(key, 0);
        RegCloseKey(key);
        return 1;
    }
    if (shell) {
        const wchar_t* dll = sizeof(void*) == 8 ? launch::kSteamClient64NameW : launch::kSteamClientNameW;
        if (!inject_dll(process.hProcess, here + L"\\" + dll)) {
            report(L"cannot inject fumarole's steamclient for the SteamStub shell");
            TerminateProcess(process.hProcess, 1);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            set_pid(key, 0);
            RegCloseKey(key);
            return 1;
        }
        ResumeThread(process.hThread);
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    set_pid(key, 0);
    RegCloseKey(key);
    return static_cast<int>(exit_code);
}

} // namespace

} // namespace fumarole::launcher

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/,
                    int /*show*/) {
    return fumarole::launcher::run();
}
