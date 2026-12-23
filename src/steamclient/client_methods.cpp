#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamClient: pipes, the global user, and the other interfaces by version string.
namespace fumarole::steamclient {

namespace {

HSteamPipe FUMAROLE_THISCALL create_steam_pipe(Interface* self) {
    return self->client->create_pipe();
}

bool FUMAROLE_THISCALL release_steam_pipe(Interface* self, HSteamPipe pipe) {
    return self->client->release_pipe(pipe);
}

HSteamUser FUMAROLE_THISCALL connect_to_global_user(Interface* self, HSteamPipe pipe) {
    return self->client->connect_global_user(pipe);
}

// EAccountType's game server, with an account of its own or anonymous.
constexpr int kAccountTypeGameServer = 3;
constexpr int kAccountTypeAnonymousGameServer = 4;

HSteamUser FUMAROLE_THISCALL create_local_user(Interface* self, HSteamPipe* pipe, int type) {
    if (pipe == nullptr ||
        (type != kAccountTypeGameServer && type != kAccountTypeAnonymousGameServer)) {
        lucent::warn("steamclient", "CreateLocalUser: no user of account type {}", type);
        return 0;
    }
    return self->client->create_game_server_user(*pipe);
}

void FUMAROLE_THISCALL release_user(Interface* self, HSteamPipe pipe, HSteamUser user) {
    self->client->release_user(pipe, user);
}

void* FUMAROLE_THISCALL user_interface(Interface* self, HSteamUser /*user*/, HSteamPipe /*pipe*/,
                                       const char* version) {
    return self->client->interface(version);
}

void* FUMAROLE_THISCALL pipe_interface(Interface* self, HSteamPipe /*pipe*/, const char* version) {
    return self->client->interface(version);
}

void FUMAROLE_THISCALL set_local_ip_binding(Interface* /*self*/, std::uint32_t /*ip*/,
                                            std::uint16_t /*port*/) {
}

void FUMAROLE_THISCALL run_frame(Interface* /*self*/) {
}

std::uint32_t FUMAROLE_THISCALL ipc_call_count(Interface* /*self*/) {
    return 0;
}

// The game's hooks for warnings and for in-process call results: fumarole delivers results through
// Steam_BGetCallback, so the hooks are accepted and not called.
void FUMAROLE_THISCALL accept_hook(Interface* /*self*/, void* /*hook*/) {
}

bool FUMAROLE_THISCALL shutdown_if_all_pipes_closed(Interface* self) {
    return self->client->shut_down_if_all_pipes_closed();
}

} // namespace

std::vector<ServedMethod> client_methods() {
    std::vector<ServedMethod> methods = {
        serve("CreateSteamPipe", &create_steam_pipe),
        serve("BReleaseSteamPipe", &release_steam_pipe),
        serve("ConnectToGlobalUser", &connect_to_global_user),
        serve("CreateLocalUser", &create_local_user),
        serve("ReleaseUser", &release_user),
        serve("GetISteamUtils", &pipe_interface),
        serve("SetLocalIPBinding", &set_local_ip_binding),
        serve("RunFrame", &run_frame),
        serve("GetIPCCallCount", &ipc_call_count),
        serve("SetWarningMessageHook", &accept_hook),
        serve("BShutdownIfAllPipesClosed", &shutdown_if_all_pipes_closed),
        serve("Set_SteamAPI_CPostAPIResultInProcess", &accept_hook),
        serve("Remove_SteamAPI_CPostAPIResultInProcess", &accept_hook),
        serve("Set_SteamAPI_CCheckCallbackRegisteredInProcess", &accept_hook),
    };
    for (std::string_view name : {"GetISteamUser",
                                  "GetISteamGameServer",
                                  "GetISteamFriends",
                                  "GetISteamMatchmaking",
                                  "GetISteamMatchmakingServers",
                                  "GetISteamGenericInterface",
                                  "GetISteamUserStats",
                                  "GetISteamGameServerStats",
                                  "GetISteamApps",
                                  "GetISteamNetworking",
                                  "GetISteamRemoteStorage",
                                  "GetISteamScreenshots",
                                  "GetISteamHTTP",
                                  "GetISteamUnifiedMessages",
                                  "GetISteamController",
                                  "GetISteamUGC",
                                  "GetISteamAppList",
                                  "GetISteamMusic",
                                  "GetISteamMusicRemote",
                                  "GetISteamHTMLSurface",
                                  "GetISteamInventory",
                                  "GetISteamVideo",
                                  "GetISteamGameSearch",
                                  "GetISteamParentalSettings",
                                  "GetISteamInput",
                                  "GetISteamParties",
                                  "GetISteamRemotePlay"}) {
        methods.push_back(serve(name, &user_interface));
    }
    return methods;
}

} // namespace fumarole::steamclient
