// fumarole-make-program.exe <Valve's files> <app id>: has Steam make a game's program for this
// Windows folder, through Valve's own client library, and ends. See
// launch/program_maker_contract.h.
#include "account/token_store.h"
#include "launch/launcher_contract.h"
#include "launch/program_maker_contract.h"
#include "launcher/owned_handle.h"
#include "program_maker/steam_folder_keys.h"
#include "program_maker/valve_library.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace fumarole::program_maker {

namespace {

constexpr DWORD kSignInMilliseconds = 60000;
constexpr DWORD kBeginMilliseconds = 60000;
constexpr DWORD kAskAgainMilliseconds = 1000;
constexpr DWORD kFrameMilliseconds = 10;
constexpr std::size_t kLongestAccount = 4096;

void say(const std::string& step) {
    std::printf("%s%s\n", launch::kReportPrefix, step.c_str());
    std::fflush(stdout);
}

int fail(const std::string& why) {
    say(launch::kStepFailed + why);
    return 1;
}

void wipe(std::string& secret) {
    SecureZeroMemory(secret.data(), secret.size());
    secret.clear();
}

// The line in the caller's file, which is gone afterwards.
std::string account_line(const std::wstring& folder) {
    const std::string name = launch::kAccountFile;
    const std::wstring path = folder + L"\\" + std::wstring(name.begin(), name.end());
    std::string line(kLongestAccount, '\0');
    DWORD count = 0;
    {
        const launcher::OwnedHandle file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                                     nullptr, OPEN_EXISTING, 0, nullptr));
        if (!file.valid() || ReadFile(file.get(), line.data(), static_cast<DWORD>(line.size()),
                                      &count, nullptr) == 0) {
            count = 0;
        }
    }
    DeleteFileW(path.c_str());
    line.resize(count);
    return line;
}

// Sets `gone` once the caller has closed stdin; never where there is no stdin.
void watch_caller(const std::shared_ptr<std::atomic<bool>>& gone) {
    char byte = 0;
    DWORD count = 0;
    bool watching = false;
    while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), &byte, 1, &count, nullptr) != 0 && count == 1) {
        watching = true;
    }
    if (watching) {
        *gone = true;
    }
}

// Whether a launcher or a holder has this Wine session (launcher/session_display.h).
bool session_shared() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, launch::kSessionKeyW, 0, KEY_QUERY_VALUE, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(key);
    return true;
}

std::string refusal(const char* what, int result) {
    return std::string(what) + " (Steam's result " + std::to_string(result) + ")";
}

int make(ValveLibrary& library, std::uint32_t app_id, const std::atomic<bool>& gone) {
    const DWORD started = GetTickCount();
    DWORD signed_in_at = 0;
    DWORD asked_at = 0;
    bool signed_in = false;
    bool making = false;
    for (; !gone; Sleep(kFrameMilliseconds)) {
        const std::optional<ValveLibrary::Event> event = library.run();
        const DWORD now = GetTickCount();
        if (event && event->kind == ValveLibrary::Event::Kind::SignInFailed && !signed_in) {
            return fail(refusal("Steam refused the sign-in", event->result));
        }
        if (event && event->kind == ValveLibrary::Event::Kind::MakingEnded &&
            event->app_id == app_id) {
            return event->result == 1
                       ? 0
                       : fail(refusal("Steam did not make the program", event->result));
        }
        if (now - started > launch::kProgramMakerSeconds * 1000) {
            return fail("Steam did not finish in time");
        }
        if (!signed_in) {
            if (library.signed_in()) {
                signed_in = true;
                signed_in_at = now;
            } else if (now - started > kSignInMilliseconds) {
                return fail("no sign-in at Steam in time");
            }
            continue;
        }
        if (making || (asked_at != 0 && now - asked_at < kAskAgainMilliseconds)) {
            continue;
        }
        // Steam begins only once the library has read the app's info.
        asked_at = now;
        if (library.installed(app_id) && library.make_programs(app_id) > 0) {
            making = true;
            say(launch::kStepMaking);
        } else if (now - signed_in_at > kBeginMilliseconds) {
            return fail("Steam has nothing to make for this game");
        }
    }
    return fail("the caller is gone");
}

int run(const std::wstring& folder, std::uint32_t app_id) {
    std::string line = account_line(folder);
    account::StoredAccount account = account::account_from_json(line);
    wipe(line);
    // Shared with a thread that may outlive this call.
    const auto gone = std::make_shared<std::atomic<bool>>(false);
    std::thread(watch_caller, gone).detach();
    if (session_shared()) {
        say(launch::kStepSessionShared);
    }
    const SteamFolderKeys keys(folder, app_id);
    std::string why;
    std::optional<ValveLibrary> library = ValveLibrary::load(folder, why);
    if (!library) {
        return fail(why);
    }
    say(launch::kStepSigningIn);
    library->sign_in(account.account_name, account.steam_id, account.refresh_token);
    wipe(account.refresh_token);
    return make(*library, app_id, *gone);
}

} // namespace

} // namespace fumarole::program_maker

int wmain(int argc, wchar_t** argv) {
    int status = 2;
    if (argc != 3) {
        std::fputs("usage: fumarole-make-program <folder of Valve's files> <app id>\n", stderr);
    } else {
        try {
            status = fumarole::program_maker::run(
                argv[1], static_cast<std::uint32_t>(std::wcstoul(argv[2], nullptr, 10)));
        } catch (const std::exception& error) {
            status = fumarole::program_maker::fail(error.what());
        }
    }
    // The library's own threads are never joined; an ordinary exit would wait for them.
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(status));
    return status;
}
