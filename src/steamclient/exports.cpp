// The DLL boundary a game's steam_api.dll binds by name: CreateInterface and the callback pump.
#include "config/config.h"
#include "steamclient/client.h"

#include <lucent/log.h>

#include <windows.h>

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

BOOL WINAPI DllMain(HINSTANCE /*module*/, DWORD reason, LPVOID reserved) {
    // At process exit other threads are already gone and the loader lock is held: leave the
    // client to the OS instead of running its destructor.
    if (reason == DLL_PROCESS_DETACH && reserved != nullptr) {
        [[maybe_unused]] fumarole::steamclient::Client* left_to_os =
            fumarole::steamclient::client_instance.release();
    }
    return TRUE;
}
