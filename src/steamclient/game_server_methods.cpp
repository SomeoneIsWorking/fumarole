#include "steamclient/client.h"
#include "steamclient/served.h"

#include <lucent/log.h>

// ISteamGameServer: a server the game runs in its own process. fumarole does not log it on to
// Steam, so it is set up like any other and told that Steam cannot be reached.
namespace fumarole::steamclient {

namespace {

constexpr int kResultNoConnection = 3;
constexpr int kAuthSessionInvalidTicket = 1;
constexpr int kUserLicenceNotAuthenticated = 2;

bool FUMAROLE_THISCALL init_game_server(Interface* self, std::uint32_t /*ip*/,
                                        std::uint16_t /*game_port*/, std::uint16_t /*query_port*/,
                                        std::uint32_t flags, AppId app, const char* version) {
    lucent::info("steamclient", "InitGameServer: app {}, version {}, flags {:#x}", app,
                 version != nullptr ? version : "", flags);
    return self->client->app_id() == app;
}

void log_on_refused(Interface* self) {
    lucent::info("steamclient", "game server log on -> no connection (servers stay offline)");
    self->client->game_server_callbacks().post(
        kSteamServerConnectFailure, SteamServerConnectFailurePayload{kResultNoConnection, false});
}

void FUMAROLE_THISCALL log_on(Interface* self, const char* /*token*/) {
    log_on_refused(self);
}

void FUMAROLE_THISCALL log_on_anonymous(Interface* self) {
    log_on_refused(self);
}

void FUMAROLE_THISCALL log_off(Interface* /*self*/) {
}

bool FUMAROLE_THISCALL logged_on(Interface* /*self*/) {
    return false;
}

bool FUMAROLE_THISCALL secure(Interface* /*self*/) {
    return false;
}

bool FUMAROLE_THISCALL restart_requested(Interface* /*self*/) {
    return false;
}

Returned<SteamId>* FUMAROLE_THISCALL no_steam_id(Interface* /*self*/, Returned<SteamId>* out) {
    out->value.value = 0;
    return out;
}

// What a server tells the server browser: taken, and shown to nobody while it is offline.
void FUMAROLE_THISCALL take_text(Interface* /*self*/, const char* /*text*/) {
}

void FUMAROLE_THISCALL take_flag(Interface* /*self*/, bool /*flag*/) {
}

void FUMAROLE_THISCALL take_count(Interface* /*self*/, int /*count*/) {
}

void FUMAROLE_THISCALL take_port(Interface* /*self*/, std::uint16_t /*port*/) {
}

void FUMAROLE_THISCALL take_key_value(Interface* /*self*/, const char* /*key*/,
                                      const char* /*value*/) {
}

void FUMAROLE_THISCALL clear_key_values(Interface* /*self*/) {
}

int FUMAROLE_THISCALL begin_auth_session(Interface* /*self*/, const void* /*ticket*/, int /*size*/,
                                         SteamId /*user*/) {
    lucent::info("steamclient", "game server BeginAuthSession -> invalid ticket (offline)");
    return kAuthSessionInvalidTicket;
}

void FUMAROLE_THISCALL end_auth_session(Interface* /*self*/, SteamId /*user*/) {
}

int FUMAROLE_THISCALL user_has_licence(Interface* /*self*/, SteamId /*user*/, AppId /*app*/) {
    return kUserLicenceNotAuthenticated;
}

bool FUMAROLE_THISCALL handle_incoming_packet(Interface* /*self*/, const void* /*data*/,
                                              int /*size*/, std::uint32_t /*ip*/,
                                              std::uint16_t /*port*/) {
    return false;
}

int FUMAROLE_THISCALL next_outgoing_packet(Interface* /*self*/, void* /*out*/, int /*max_size*/,
                                           std::uint32_t* /*ip*/, std::uint16_t* /*port*/) {
    return 0;
}

} // namespace

std::vector<ServedMethod> game_server_methods() {
    return {
        serve("InitGameServer", &init_game_server),
        serve("SetProduct", &take_text),
        serve("SetGameDescription", &take_text),
        serve("SetModDir", &take_text),
        serve("SetDedicatedServer", &take_flag),
        serve("LogOn", &log_on),
        serve("LogOnAnonymous", &log_on_anonymous),
        serve("LogOff", &log_off),
        serve("BLoggedOn", &logged_on),
        serve("BSecure", &secure),
        serve_returning<&no_steam_id>("GetSteamID"),
        serve("WasRestartRequested", &restart_requested),
        serve("SetMaxPlayerCount", &take_count),
        serve("SetBotPlayerCount", &take_count),
        serve("SetServerName", &take_text),
        serve("SetMapName", &take_text),
        serve("SetPasswordProtected", &take_flag),
        serve("SetSpectatorPort", &take_port),
        serve("SetSpectatorServerName", &take_text),
        serve("ClearAllKeyValues", &clear_key_values),
        serve("SetKeyValue", &take_key_value),
        serve("SetGameTags", &take_text),
        serve("SetGameData", &take_text),
        serve("SetRegion", &take_text),
        serve("EnableHeartbeats", &take_flag),
        serve("SetAdvertiseServerActive", &take_flag),
        serve("BeginAuthSession", &begin_auth_session),
        serve("EndAuthSession", &end_auth_session),
        serve("UserHasLicenseForApp", &user_has_licence),
        serve("HandleIncomingPacket", &handle_incoming_packet),
        serve("GetNextOutgoingPacket", &next_outgoing_packet),
    };
}

} // namespace fumarole::steamclient
