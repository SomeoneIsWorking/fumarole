#include "steamclient/client.h"
#include "steamclient/networking_identity.h"
#include "steamclient/served.h"

#include <lucent/log.h>

#include <charconv>
#include <filesystem>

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

HAuthTicket issue_auth_session_ticket(Client& client, void* ticket, int max_size,
                                      std::uint32_t* size, const NetworkingIdentity* remote) {
    IssuedAuthTicket issued =
        client.connection().issue_auth_ticket(client.app_id(), identity_string(remote));
    lucent::info("steamclient", "auth session ticket bound to remote identity: {}",
                 identity_kind(remote));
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

HAuthTicket FUMAROLE_THISCALL auth_session_ticket(Interface* self, void* ticket, int max_size,
                                                  std::uint32_t* size) {
    return issue_auth_session_ticket(*self->client, ticket, max_size, size, nullptr);
}

// SteamUser022 and later name the system that will validate the ticket.
HAuthTicket FUMAROLE_THISCALL bound_auth_session_ticket(Interface* self, void* ticket, int max_size,
                                                        std::uint32_t* size,
                                                        const NetworkingIdentity* remote) {
    return issue_auth_session_ticket(*self->client, ticket, max_size, size, remote);
}

// The app's user data folder: `local` under fumarole's per-app user data.
bool FUMAROLE_THISCALL user_data_folder(Interface* self, char* buffer, int size) {
    const std::filesystem::path& folder = self->client->user_data().local_dir();
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    std::string text = folder.string();
    bool fits = buffer != nullptr && size > 0 && text.size() < static_cast<std::size_t>(size);
    if (fits) {
        std::memcpy(buffer, text.c_str(), text.size() + 1);
    }
    lucent::info("steamclient", "GetUserDataFolder -> {}", fits ? text : "buffer too small");
    return fits && !error;
}

// fumarole has no voice decoder; 0 reports none.
std::uint32_t FUMAROLE_THISCALL voice_optimal_sample_rate(Interface* self) {
    if (self->client->first_call("GetVoiceOptimalSampleRate")) {
        lucent::info("steamclient", "GetVoiceOptimalSampleRate -> 0 (voice not available)");
    }
    return 0;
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

// The SteamUser version number from "SteamUser023".
int user_version(const InterfaceSpec& spec) {
    std::string_view digits = spec.version.substr(spec.version.find_first_of("0123456789"));
    int version = 0;
    std::from_chars(digits.data(), digits.data() + digits.size(), version);
    return version;
}

constexpr int kFirstIdentityBoundVersion = 22;

} // namespace

std::vector<ServedMethod> user_methods(const InterfaceSpec& spec) {
    return {
        serve("GetHSteamUser", &get_hsteam_user),
        serve("BLoggedOn", &logged_on),
        serve_returning<&steam_id>("GetSteamID"),
        user_version(spec) >= kFirstIdentityBoundVersion
            ? serve("GetAuthSessionTicket", &bound_auth_session_ticket)
            : serve("GetAuthSessionTicket", &auth_session_ticket),
        serve("GetUserDataFolder", &user_data_folder),
        serve("GetVoiceOptimalSampleRate", &voice_optimal_sample_rate),
        serve("CancelAuthTicket", &cancel_auth_ticket),
        serve("RequestEncryptedAppTicket", &request_encrypted_app_ticket),
        serve("GetEncryptedAppTicket", &encrypted_app_ticket),
    };
}

} // namespace fumarole::steamclient
