// fumarole-launch.exe <game.exe> [arguments]: runs a Windows game with fumarole's steamclient.
// fumarole-launch.exe --stop <token>: ends the launch with that token (launch_job.h).
// fumarole-launch.exe --hold-prefix: keeps the prefix's Wine session up for its owner.
//
// A game's steam_api loads the steamclient named in HKCU\Software\Valve\Steam\ActiveProcess
// (SteamClientDll, SteamClientDll64) only while the process with the key's `pid` is running. This
// launcher is that process: it points the key at the steamclient DLLs beside it, starts the game
// in its own job object and waits for it or for its stop.
#include "launch/launcher_contract.h"
#include "launcher/active_process.h"
#include "launcher/install_scripts.h"
#include "launcher/launch_job.h"
#include "launcher/popcap_prefix.h"
#include "launcher/report.h"
#include "launcher/script_registry.h"
#include "launcher/session_display.h"
#include "launcher/start_channel.h"
#include "launcher/steam_folder.h"
#include "launcher/steamstub_start.h"

#include <windows.h>

#include <shellapi.h>

#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::launcher {

namespace {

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

std::vector<std::wstring> command_arguments() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring> arguments;
    if (argv != nullptr) {
        arguments.assign(argv, argv + argc);
        LocalFree(static_cast<HLOCAL>(static_cast<void*>(argv)));
    }
    return arguments;
}

// The session's shared processes come up from here, outside every game's job: wineboot (services)
// when this is the session's first process, explorer through the desktop. Then this process keeps
// the session alive until its owner ends it with `wineserver -k`. A session already held is
// reported ready and left to its holder.
int hold_prefix() {
    if (!join_session_display()) {
        return launch::kOtherDisplayExitCode;
    }
    const OwnedHandle held(CreateMutexW(nullptr, FALSE, L"fumarole-prefix-held"));
    const bool already_held = GetLastError() == ERROR_ALREADY_EXISTS;
    GetDesktopWindow();
    std::fputs(launch::kPrefixReadyLine, stdout);
    std::fputs("\n", stdout);
    std::fflush(stdout);
    if (already_held) {
        return 0;
    }
    Sleep(INFINITE);
    return 0;
}

int run_game(const std::wstring& game) {
    if (!join_session_display()) {
        return launch::kOtherDisplayExitCode;
    }
    std::optional<LaunchJob> job =
        LaunchJob::enter(environment_value(launch::kLaunchTokenVariableW));
    if (!job) {
        return 1;
    }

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

    if (const std::wstring scripts = environment_value(launch::kRegistryScriptsVariableW);
        !scripts.empty()) {
        write_script_registry(scripts, environment_value(launch::kAppLanguageVariableW));
    }
    ready_popcap_prefix(game);
    name_steam_folder();

    const std::wstring here = own_directory();
    if (!ActiveProcess().register_launcher(here)) {
        return 1;
    }
    std::optional<StartChannel> start_channel;
    if (!environment_value(launch::kStartChannelVariableW).empty()) {
        start_channel.emplace(job->handle());
    }
    // SteamStub shell mode: a strong-mode game's DRM verifies the steamclient it loads is Valve's
    // own signed binary, so the game gets a view of ActiveProcess naming the genuine steamclient
    // and fumarole's steamclient is injected into it to redirect the genuine CreateInterface, or,
    // in a game's own launcher, to ready the game that one starts
    // (docs/plans/steamstub-signed-shell.md).
    const std::wstring genuine = environment_value(launch::kGenuineSteamclientDirVariableW);
    const bool shell = !genuine.empty();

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
        ActiveProcess().release();
        return 1;
    }
    const OwnedHandle game_process(process.hProcess);
    const OwnedHandle game_thread(process.hThread);
    const auto end_launch = [&] {
        ActiveProcess registry;
        if (shell) {
            registry.close_steamstub_view(process.dwProcessId);
        }
        registry.release();
    };
    if (shell) {
        const wchar_t* dll =
            sizeof(void*) == 8 ? launch::kSteamClient64NameW : launch::kSteamClientNameW;
        if (!ready_steamstub_program(process, genuine, here + L"\\" + dll)) {
            report(L"cannot prepare the SteamStub shell");
            TerminateProcess(game_process.get(), 1);
            end_launch();
            return 1;
        }
        ResumeThread(game_thread.get());
    }
    const HANDLE waits[] = {game_process.get(), job->stop_event()};
    const DWORD count = job->stop_event() != nullptr ? 2 : 1;
    const DWORD woke = WaitForMultipleObjects(count, waits, FALSE, INFINITE);
    end_launch();
    if (woke == WAIT_OBJECT_0 + 1) {
        note(L"stopped; ending the game's processes");
        job->end(launch::kStoppedExitCode);
    }
    DWORD exit_code = 0;
    GetExitCodeProcess(game_process.get(), &exit_code);
    return static_cast<int>(exit_code);
}

int run() {
    const std::vector<std::wstring> arguments = command_arguments();
    if (arguments.size() == 3 && arguments[1] == launch::kStopArgumentW) {
        return stop_launch(arguments[2]);
    }
    if (arguments.size() == 2 && arguments[1] == launch::kHoldPrefixArgumentW) {
        return hold_prefix();
    }
    if (arguments.size() < 2) {
        std::fwprintf(stderr, L"usage: fumarole-launch <game.exe> [arguments] | --stop <token> | "
                              L"--hold-prefix\n");
        return 2;
    }
    return run_game(arguments[1]);
}

} // namespace

} // namespace fumarole::launcher

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/,
                    int /*show*/) {
    return fumarole::launcher::run();
}
