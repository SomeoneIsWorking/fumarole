#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamUtils: the app id, Steam's clock and country, and API call results.
namespace fumarole::steamclient {

namespace {

std::uint32_t FUMAROLE_THISCALL seconds_since_app_active(Interface* self) {
    auto elapsed = std::chrono::steady_clock::now() - self->client->started();
    return static_cast<std::uint32_t>(
        std::chrono::duration_cast<std::chrono::seconds>(elapsed).count());
}

std::uint32_t FUMAROLE_THISCALL connected_universe(Interface* /*self*/) {
    return kUniversePublic;
}

std::uint32_t FUMAROLE_THISCALL server_real_time(Interface* self) {
    return self->client->connection().server_time();
}

const char* FUMAROLE_THISCALL ip_country(Interface* self) {
    return self->client->ip_country();
}

bool FUMAROLE_THISCALL api_call_completed(Interface* self, SteamAPICall call, bool* failed) {
    return self->client->callbacks().call_completed(call, failed);
}

int FUMAROLE_THISCALL api_call_failure_reason(Interface* self, SteamAPICall call) {
    return self->client->callbacks().call_failure(call);
}

bool FUMAROLE_THISCALL api_call_result(Interface* self, SteamAPICall call, void* out, int size,
                                       int callback, bool* failed) {
    return self->client->callbacks().call_result(call, out, size, callback, failed);
}

void FUMAROLE_THISCALL run_frame(Interface* /*self*/) {
}

std::uint32_t FUMAROLE_THISCALL ipc_call_count(Interface* /*self*/) {
    return 0;
}

void FUMAROLE_THISCALL accept_warning_hook(Interface* /*self*/, void* /*hook*/) {
}

AppId FUMAROLE_THISCALL app_id(Interface* self) {
    return self->client->app_id();
}

const char* FUMAROLE_THISCALL ui_language(Interface* /*self*/) {
    return account::kClientLanguage;
}

// fumarole runs games under Wine on a desktop, not in Steam Deck's Steam.
bool FUMAROLE_THISCALL running_on_steam_deck(Interface* self) {
    if (self->client->first_call("IsSteamRunningOnSteamDeck")) {
        lucent::info("steamclient", "IsSteamRunningOnSteamDeck -> false");
    }
    return false;
}

} // namespace

std::vector<ServedMethod> utils_methods() {
    return {
        serve("GetSecondsSinceAppActive", &seconds_since_app_active),
        serve("GetConnectedUniverse", &connected_universe),
        serve("GetServerRealTime", &server_real_time),
        serve("GetIPCountry", &ip_country),
        serve("IsAPICallCompleted", &api_call_completed),
        serve("GetAPICallFailureReason", &api_call_failure_reason),
        serve("GetAPICallResult", &api_call_result),
        serve("RunFrame", &run_frame),
        serve("GetIPCCallCount", &ipc_call_count),
        serve("SetWarningMessageHook", &accept_warning_hook),
        serve("GetAppID", &app_id),
        serve("GetSteamUILanguage", &ui_language),
        serve("IsSteamRunningOnSteamDeck", &running_on_steam_deck),
    };
}

} // namespace fumarole::steamclient
