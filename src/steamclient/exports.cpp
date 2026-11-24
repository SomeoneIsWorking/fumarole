// The DLL boundary a game's steam_api.dll binds by name: CreateInterface and the callback pump.
// The same file is staged as steam.dll for games of the Steam2 era (Zuma Deluxe), which load it by
// that name and call its C functions instead: the Steam2 exports at the end.
#include "config/config.h"
#include "steamclient/client.h"

#include <lucent/log.h>

#include <windows.h>

#include <cstring>
#include <exception>
#include <memory>
#include <mutex>

namespace fumarole::steamclient {

namespace {

// The one client of this process, created by the first CreateInterface.
std::unique_ptr<Client> client_instance;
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

extern "C" __declspec(dllexport) void* CreateInterface(const char* version, int* return_code) {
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

extern "C" __declspec(dllexport) bool Steam_BGetCallback(HSteamPipe /*pipe*/, CallbackMsg* message,
                                                         std::int32_t* call) {
    fumarole::steamclient::Client* client = fumarole::steamclient::existing_client();
    if (call != nullptr) {
        *call = 0;
    }
    return client != nullptr && message != nullptr && client->callbacks().next(message);
}

extern "C" __declspec(dllexport) void Steam_FreeLastCallback(HSteamPipe /*pipe*/) {
    if (fumarole::steamclient::Client* client = fumarole::steamclient::existing_client()) {
        client->callbacks().free_last();
    }
}

extern "C" __declspec(dllexport) bool Steam_GetAPICallResult(HSteamPipe /*pipe*/, SteamAPICall call,
                                                             void* result, int size, int callback,
                                                             bool* failed) {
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

extern "C" __declspec(dllexport) int SteamStartup(unsigned int /*using_mask*/, TSteamError* error) {
    no_error(error);
    try {
        fumarole::steamclient::client();
    } catch (const std::exception& failure) {
        lucent::error("steamclient", "SteamStartup failed: {}", failure.what());
        if (error != nullptr) {
            error->code = 1;
            strncpy_s(error->description, failure.what(), _TRUNCATE);
        }
        return 0;
    }
    lucent::info("steamclient", "Steam2 SteamStartup: steam.dll is fumarole's");
    return kSteamOk;
}

extern "C" __declspec(dllexport) int SteamSetUser(const char* /*user*/, int* user_set,
                                                  TSteamError* error) {
    no_error(error);
    if (user_set != nullptr) {
        *user_set = 1;
    }
    return kSteamOk;
}

extern "C" __declspec(dllexport) int SteamIsAppSubscribed(unsigned int app, int* subscribed,
                                                          int* pending, TSteamError* error) {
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

extern "C" __declspec(dllexport) int SteamBlockingCall(int /*call*/, unsigned int /*tick_ms*/,
                                                       TSteamError* error) {
    no_error(error);
    return kSteamOk;
}

extern "C" __declspec(dllexport) int SteamCleanup(TSteamError* error) {
    no_error(error);
    return kSteamOk;
}

BOOL WINAPI DllMain(HINSTANCE /*module*/, DWORD reason, LPVOID reserved) {
    // At process exit other threads are already gone and the loader lock is held: leave the
    // client to the OS instead of running its destructor.
    if (reason == DLL_PROCESS_DETACH && reserved != nullptr) {
        [[maybe_unused]] fumarole::steamclient::Client* left_to_os =
            fumarole::steamclient::client_instance.release();
    }
    return TRUE;
}
