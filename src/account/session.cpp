#include "account/session.h"

#include "account/logon_refusal.h"

#include <steammessages_clientserver_2.pb.h>
#include <steammessages_clientserver_login.pb.h>

#include <lucent/log.h>

#include <algorithm>
#include <random>
#include <stdexcept>

namespace fumarole::account {

namespace {

constexpr std::uint32_t kPrivateIpMask = 0xBAADF00DU;
constexpr std::uint64_t kDesktopInstanceSteamId = 0x0110000100000000ULL;
constexpr auto kLogonTimeout = std::chrono::seconds(30);
constexpr auto kLicenceTimeout = std::chrono::seconds(30);

// Steam keys a session by its obfuscated private IP (the logon ID) and ends the one a new logon of
// the same account and ID replaces, so each logon takes its own.
std::uint32_t logon_id() {
    std::random_device entropy;
    std::uint32_t id = 0;
    while (id == 0) {
        id = entropy();
    }
    return id;
}

} // namespace

Session::Session(cm::Client& client, const StoredAccount& account, std::uint64_t client_instance_id)
    : client_(client) {
    client_.on(cm::EMsg::ClientGameConnectTokens, [this](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientGameConnectTokens>();
        std::lock_guard lock(mutex_);
        for (const std::string& token : message.tokens()) {
            tokens_.push_back(token);
        }
        while (tokens_.size() > message.max_tokens_to_keep()) {
            tokens_.pop_front();
        }
        lucent::info("session", "{} game connect tokens held", tokens_.size());
    });
    client_.on(cm::EMsg::ClientAccountInfo, [this](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientAccountInfo>();
        std::lock_guard lock(mutex_);
        persona_name_ = message.persona_name();
        ip_country_ = message.ip_country();
    });
    client_.on(cm::EMsg::ClientLoggedOff, [](const cm::Packet& packet) {
        auto message = packet.parse<CMsgClientLoggedOff>();
        lucent::error("session", "Steam logged this session off (EResult {})", message.eresult());
    });
    licence_packet_ = client_.expect(cm::EMsg::ClientLicenseList);
    auto response = client_.expect(cm::EMsg::ClientLogOnResponse);

    CMsgClientLogon logon;
    logon.set_protocol_version(cm::kProtocolVersion);
    logon.set_client_os_type(static_cast<std::uint32_t>(kOsTypeLinuxUnknown));
    logon.set_client_language(kClientLanguage);
    logon.set_cell_id(0);
    logon.set_client_package_version(1771);
    logon.set_supports_rate_limit_response(true);
    logon.set_should_remember_password(true);
    logon.set_machine_name(kMachineName);
    logon.set_chat_mode(2);
    const std::uint32_t id = logon_id();
    logon.mutable_obfuscated_private_ip()->set_v4(id ^ kPrivateIpMask);
    logon.set_deprecated_obfustucated_private_ip(id ^ kPrivateIpMask);
    logon.set_account_name(account.account_name);
    logon.set_access_token(account.refresh_token);
    if (client_instance_id != 0) {
        logon.set_client_instance_id(client_instance_id);
    }

    CMsgProtoBufHeader header;
    header.set_steamid(account.steam_id != 0 ? account.steam_id : kDesktopInstanceSteamId);
    header.set_client_sessionid(0);
    client_.send(cm::EMsg::ClientLogon, header, logon);

    if (response.wait_for(kLogonTimeout) != std::future_status::ready) {
        throw std::runtime_error("no logon response from " + client_.server());
    }
    cm::Packet packet = response.get();
    auto body = packet.parse<CMsgClientLogonResponse>();
    check_logon(body.eresult(), body.eresult_extended());
    steam_id_ = packet.header.steamid();
    cell_id_ = body.cell_id();
    server_time_at_logon_ = body.rtime32_server_time();
    client_instance_id_ = body.client_instance_id();
    if (client_instance_id != 0) {
        lucent::info("session", "client instance {} asked for, Steam gave {}", client_instance_id,
                     client_instance_id_);
    }
    if (body.has_public_ip() && body.public_ip().has_v4()) {
        public_ip_ = body.public_ip().v4();
    }
    int heartbeat = body.legacy_out_of_game_heartbeat_seconds() > 0
                        ? body.legacy_out_of_game_heartbeat_seconds()
                        : body.heartbeat_seconds();
    client_.start_heartbeat(std::chrono::seconds(std::max(heartbeat, 5)));
    lucent::info("session", "logged on, heartbeat {} s", heartbeat);
}

Session::Session(cm::Client& client, const StoredSignIn& sign_in, std::uint64_t client_instance_id)
try : Session(client, sign_in.account(), client_instance_id) {
    sign_in.accepted();
} catch (const LogonRefused& refusal) {
    sign_in.refused(refusal);
}

Session::~Session() {
    if (client_.connected()) {
        try {
            CMsgClientLogOff logoff;
            client_.send_last(cm::EMsg::ClientLogOff, logoff);
        } catch (const std::exception& failure) {
            lucent::warn("session", "log off failed: {}", failure.what());
        }
    }
}

void Session::receive_licences() {
    if (licence_packet_.wait_for(kLogonTimeout) != std::future_status::ready) {
        throw std::runtime_error("Steam sent no licence list");
    }
    licences_ = licence_packet_.get().parse<CMsgClientLicenseList>();
    if (licences_.eresult() != cm::kResultOk) {
        throw std::runtime_error("licence list carried EResult " +
                                 std::to_string(licences_.eresult()));
    }
    licences_ready_ = true;
}

const CMsgClientLicenseList& Session::licence_list() {
    if (!licences_ready_) {
        receive_licences();
    }
    return licences_;
}

bool Session::request_free_licence(std::uint32_t app_id) {
    // The logon's list first, so the next one to arrive is the one with the new licence.
    static_cast<void>(licence_list());
    licence_packet_ = client_.expect(cm::EMsg::ClientLicenseList);
    CMsgClientRequestFreeLicense request;
    request.add_appids(app_id);
    const auto response =
        client_.call(cm::EMsg::ClientRequestFreeLicense, request, kLicenceTimeout)
            .parse<CMsgClientRequestFreeLicenseResponse>();
    const bool granted = std::ranges::find(response.granted_appids(), app_id) !=
                         response.granted_appids().end();
    lucent::info("session", "free licence for app {}: {} (EResult {}, {} packages)", app_id,
                 granted ? "granted" : "refused", response.eresult(),
                 response.granted_packageids_size());
    if (granted) {
        receive_licences();
    }
    return granted;
}

std::optional<std::string> Session::take_game_connect_token() {
    std::lock_guard lock(mutex_);
    if (tokens_.empty()) {
        return std::nullopt;
    }
    std::string token = std::move(tokens_.front());
    tokens_.pop_front();
    return token;
}

std::size_t Session::game_connect_tokens_left() {
    std::lock_guard lock(mutex_);
    return tokens_.size();
}

std::string Session::persona_name() {
    std::lock_guard lock(mutex_);
    return persona_name_;
}

std::string Session::ip_country() {
    std::lock_guard lock(mutex_);
    return ip_country_;
}

} // namespace fumarole::account
