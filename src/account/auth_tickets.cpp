#include "account/auth_tickets.h"

#include <lucent/log.h>
#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <optional>

namespace fumarole::account {

namespace {

// Session header: size, always 1, ticket type, public IP, private IP, timestamp, sequence.
constexpr std::uint32_t kSessionHeaderSize = 24;
constexpr std::uint32_t kSessionHeaderOne = 1;
constexpr std::uint32_t kTicketTypeAuthSession = 2;

void append_u32(std::string& out, std::uint32_t value) {
    char bytes[sizeof value];
    std::memcpy(bytes, &value, sizeof value);
    out.append(bytes, sizeof value);
}

std::uint32_t crc_of(const std::string& bytes) {
    return static_cast<std::uint32_t>(
        crc32(0L, reinterpret_cast<const Bytef*>(bytes.data()), static_cast<uInt>(bytes.size())));
}

} // namespace

AuthTickets::AuthTickets(Session& session, Tickets& tickets)
    : session_(session), tickets_(tickets) {
    session_.client().on(cm::EMsg::ClientAuthListAck, [this](const cm::Packet& packet) {
        auto ack = packet.parse<CMsgClientAuthListAck>();
        Acknowledged handler;
        {
            std::lock_guard lock(mutex_);
            handler = acknowledged_;
        }
        for (std::uint32_t crc : ack.ticket_crc()) {
            if (handler) {
                handler(crc);
            }
        }
    });
}

void AuthTickets::on_acknowledged(Acknowledged handler) {
    std::lock_guard lock(mutex_);
    acknowledged_ = std::move(handler);
}

AuthSessionTicket AuthTickets::issue(std::uint32_t app_id, const std::string& remote_identity) {
    AuthSessionTicket out;
    OwnershipTicket ownership = tickets_.app_ownership_ticket(app_id);
    if (ownership.eresult != cm::kResultOk) {
        out.eresult = ownership.eresult;
        return out;
    }
    std::optional<std::string> token = session_.take_game_connect_token();
    if (!token) {
        lucent::warn("auth", "no game connect token left for an auth session ticket");
        out.eresult = cm::kResultFail;
        return out;
    }
    std::string registered;
    append_u32(registered, static_cast<std::uint32_t>(token->size()));
    registered += *token;
    append_u32(registered, kSessionHeaderSize);
    append_u32(registered, kSessionHeaderOne);
    append_u32(registered, kTicketTypeAuthSession);
    append_u32(registered, session_.public_ip());
    append_u32(registered, 0);
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    append_u32(registered, static_cast<std::uint32_t>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(now).count()));
    {
        std::lock_guard lock(mutex_);
        append_u32(registered, ++sequence_);
    }

    out.crc = crc_of(registered);
    CMsgAuthTicket entry;
    entry.set_gameid(app_id);
    entry.set_ticket(registered);
    entry.set_ticket_crc(out.crc);
    if (!remote_identity.empty()) {
        // Steam's client registers the identity NUL-terminated.
        entry.set_server_secret(remote_identity + std::string(1, '\0'));
    }
    {
        std::lock_guard lock(mutex_);
        active_[out.crc] = std::move(entry);
    }
    send_list();

    out.bytes = registered;
    append_u32(out.bytes, static_cast<std::uint32_t>(ownership.bytes.size()));
    out.bytes += ownership.bytes;
    out.eresult = cm::kResultOk;
    return out;
}

void AuthTickets::cancel(std::uint32_t crc) {
    {
        std::lock_guard lock(mutex_);
        if (active_.erase(crc) == 0) {
            return;
        }
    }
    send_list();
}

void AuthTickets::send_list() {
    CMsgClientAuthList list;
    {
        std::lock_guard lock(mutex_);
        list.set_tokens_left(static_cast<std::uint32_t>(session_.game_connect_tokens_left()));
        std::vector<std::uint32_t> apps;
        for (const auto& [crc, ticket] : active_) {
            *list.add_tickets() = ticket;
            auto app = static_cast<std::uint32_t>(ticket.gameid());
            if (std::find(apps.begin(), apps.end(), app) == apps.end()) {
                apps.push_back(app);
                list.add_app_ids(app);
            }
        }
    }
    session_.client().send(cm::EMsg::ClientAuthList, list);
}

} // namespace fumarole::account
