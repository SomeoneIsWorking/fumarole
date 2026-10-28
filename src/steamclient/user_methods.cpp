#include "steamclient/client.h"
#include "steamclient/served.h"

#include <cstring>

// ISteamUser: the signed-in account's identity and its tickets, all from Steam.
namespace fumarole::steamclient {

namespace {

HSteamUser FUMAROLE_THISCALL get_hsteam_user(Interface* /*self*/) {
    return 1;
}

bool FUMAROLE_THISCALL logged_on(Interface* self) {
    return self->client->connection().signed_in();
}

Returned<SteamId>* FUMAROLE_THISCALL steam_id(Interface* self, Returned<SteamId>* out) {
    out->value.value = self->client->connection().steam_id();
    return out;
}

HAuthTicket FUMAROLE_THISCALL auth_session_ticket(Interface* self, void* ticket, int max_size,
                                                  std::uint32_t* size) {
    Client& client = *self->client;
    IssuedAuthTicket issued = client.connection().issue_auth_ticket(client.app_id());
    if (issued.handle == kInvalidAuthTicket || ticket == nullptr ||
        static_cast<std::size_t>(max_size) < issued.bytes.size()) {
        if (size != nullptr) {
            *size = 0;
        }
        if (issued.handle != kInvalidAuthTicket) {
            client.connection().cancel_auth_ticket(issued.handle);
        }
        return kInvalidAuthTicket;
    }
    std::memcpy(ticket, issued.bytes.data(), issued.bytes.size());
    if (size != nullptr) {
        *size = static_cast<std::uint32_t>(issued.bytes.size());
    }
    return issued.handle;
}

void FUMAROLE_THISCALL cancel_auth_ticket(Interface* self, HAuthTicket ticket) {
    self->client->connection().cancel_auth_ticket(ticket);
}

SteamAPICall FUMAROLE_THISCALL request_encrypted_app_ticket(Interface* self, void* data, int size) {
    Client& client = *self->client;
    std::string user_data;
    if (data != nullptr && size > 0) {
        user_data.assign(static_cast<const char*>(data), static_cast<std::size_t>(size));
    }
    SteamAPICall call = client.callbacks().start_call();
    client.connection().request_encrypted_ticket(call, client.app_id(), std::move(user_data));
    return call;
}

bool FUMAROLE_THISCALL encrypted_app_ticket(Interface* self, void* ticket, int max_size,
                                            std::uint32_t* size) {
    std::optional<std::string> held = self->client->connection().encrypted_ticket();
    if (size != nullptr) {
        *size = held ? static_cast<std::uint32_t>(held->size()) : 0;
    }
    if (!held || ticket == nullptr || static_cast<std::size_t>(max_size) < held->size()) {
        return false;
    }
    std::memcpy(ticket, held->data(), held->size());
    return true;
}

} // namespace

std::vector<ServedMethod> user_methods() {
    return {
        serve("GetHSteamUser", &get_hsteam_user),
        serve("BLoggedOn", &logged_on),
        serve("GetSteamID", &steam_id),
        serve("GetAuthSessionTicket", &auth_session_ticket),
        serve("CancelAuthTicket", &cancel_auth_ticket),
        serve("RequestEncryptedAppTicket", &request_encrypted_app_ticket),
        serve("GetEncryptedAppTicket", &encrypted_app_ticket),
    };
}

} // namespace fumarole::steamclient
