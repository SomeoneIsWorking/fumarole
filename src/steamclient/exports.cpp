// The library boundary a game's steam_api binds by name: CreateInterface and the callback pump.
// Built as steamclient.dll for games under Wine and as steamclient.dylib for macOS builds. The
// Windows file is also staged as steam.dll for games of the Steam2 era (Zuma Deluxe), which load
// it by that name and call its C functions instead: the Steam2 exports at the end.
#include "config/config.h"
#include "steamclient/client.h"
#include "steamclient/drm_shim.h"

#include <lucent/log.h>

#ifdef _WIN32
#include <windows.h>
#define FUMAROLE_EXPORT extern "C" __declspec(dllexport)
#else
#define FUMAROLE_EXPORT extern "C" __attribute__((visibility("default")))
#endif

#include <cstdio>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>

namespace fumarole::steamclient {

namespace {

// The one client of this process, created by the first CreateInterface. Never destroyed at exit,
// where the game's other threads may still call in: DllMain leaves it to the OS on Windows, and
// elsewhere the holder itself is never destroyed.
#ifdef _WIN32
std::unique_ptr<Client> client_instance;
#else
// Out of memory while the library loads ends the process either way.
// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
std::unique_ptr<Client>& client_instance = *new std::unique_ptr<Client>;
#endif
std::mutex client_mutex;

Client* client() {
    std::lock_guard lock(client_mutex);
    if (!client_instance) {
        client_instance = std::make_unique<Client>(Config::from_environment());
    }
    return client_instance.get();
}

Client* existing_client() {
    std::lock_guard lock(client_mutex);
    return client_instance.get();
}

} // namespace

} // namespace fumarole::steamclient

using fumarole::steamclient::CallbackMsg;
using fumarole::steamclient::HSteamPipe;
using fumarole::steamclient::SteamAPICall;

FUMAROLE_EXPORT void* CreateInterface(const char* version, int* return_code) {
    fumarole::steamclient::leave_steamstub_view();
    void* object = nullptr;
    try {
        object = fumarole::steamclient::client()->interface(version);
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "CreateInterface({}) failed: {}", version, failure.what());
    }
    if (return_code != nullptr) {
        *return_code = object != nullptr ? 0 : 1;
    }
    return object;
}

FUMAROLE_EXPORT bool Steam_BGetCallback(HSteamPipe pipe, CallbackMsg* message, std::int32_t* call) {
    fumarole::steamclient::Client* client = fumarole::steamclient::existing_client();
    if (call != nullptr) {
        *call = 0;
    }
    return client != nullptr && message != nullptr && client->callbacks_of(pipe).next(message);
}

FUMAROLE_EXPORT void Steam_FreeLastCallback(HSteamPipe pipe) {
    if (fumarole::steamclient::Client* client = fumarole::steamclient::existing_client()) {
        client->callbacks_of(pipe).free_last();
    }
}

FUMAROLE_EXPORT bool Steam_GetAPICallResult(HSteamPipe /*pipe*/, SteamAPICall call, void* result,
                                            int size, int callback, bool* failed) {
    fumarole::steamclient::Client* client = fumarole::steamclient::existing_client();
    if (client == nullptr) {
        if (failed != nullptr) {
            *failed = true;
        }
        return false;
    }
    return client->callbacks().call_result(call, result, size, callback, failed);
}

// Steam2's API (steam.dll, before steam_api): cdecl C functions that fill a TSteamError and
// answer 1 for success. fumarole serves what an ownership check needs; a call handle is answered
// at once, so SteamBlockingCall has nothing to wait for.
namespace {

struct TSteamError {
    int code;
    int detailed_type;
    int detailed_code;
    char description[255];
};

constexpr int kSteamOk = 1;
constexpr int kAnsweredCall = 1;

void no_error(TSteamError* error) {
    if (error != nullptr) {
        std::memset(error, 0, sizeof *error);
    }
}

} // namespace

FUMAROLE_EXPORT int SteamStartup(unsigned int /*using_mask*/, TSteamError* error) {
    no_error(error);
    try {
        fumarole::steamclient::client();
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "SteamStartup failed: {}", failure.what());
        if (error != nullptr) {
            error->code = 1;
            std::snprintf(error->description, sizeof error->description, "%s", failure.what());
        }
        return 0;
    }
    lucent::info("steamclient", "Steam2 SteamStartup: steam.dll is fumarole's");
    return kSteamOk;
}

FUMAROLE_EXPORT int SteamSetUser(const char* /*user*/, int* user_set, TSteamError* error) {
    no_error(error);
    if (user_set != nullptr) {
        *user_set = 1;
    }
    return kSteamOk;
}

FUMAROLE_EXPORT int SteamIsAppSubscribed(unsigned int app, int* subscribed, int* pending,
                                         TSteamError* error) {
    no_error(error);
    fumarole::steamclient::Client* client = fumarole::steamclient::client();
    bool owned = client->connection().owns(app);
    lucent::info("steamclient", "Steam2 SteamIsAppSubscribed({}) -> {} ({} active licences)", app,
                 owned, client->connection().active_licences());
    if (subscribed != nullptr) {
        *subscribed = owned ? 1 : 0;
    }
    if (pending != nullptr) {
        *pending = 0;
    }
    return kAnsweredCall;
}

FUMAROLE_EXPORT int SteamBlockingCall(int /*call*/, unsigned int /*tick_ms*/, TSteamError* error) {
    no_error(error);
    return kSteamOk;
}

FUMAROLE_EXPORT int SteamCleanup(TSteamError* error) {
    no_error(error);
    return kSteamOk;
}

#ifdef _WIN32
extern "C" BOOL WINAPI DllMain(HINSTANCE /*module*/, DWORD reason, LPVOID reserved) {
    // Injected into a SteamStub game, redirect the genuine steamclient's CreateInterface to
    // fumarole's (a no-op for an ordinary game, which does not set the variable).
    if (reason == DLL_PROCESS_ATTACH) {
        fumarole::steamclient::install_drm_shim();
    }
    // At process exit other threads are already gone and the loader lock is held: leave the
    // client to the OS instead of running its destructor.
    if (reason == DLL_PROCESS_DETACH && reserved != nullptr) {
        [[maybe_unused]] fumarole::steamclient::Client* left_to_os =
            fumarole::steamclient::client_instance.release();
    }
    return TRUE;
}
#endif
