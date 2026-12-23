#include "account/game_join.h"

#include <algorithm>

namespace fumarole::account {

namespace {

// Steam's limit for one rich presence value (k_cchMaxRichPresenceValueLength).
constexpr std::size_t kMaxValue = 256;

bool plain(const std::string& line) {
    return line.size() <= kMaxValue && std::ranges::none_of(line, [](char character) {
               const auto byte = static_cast<unsigned char>(character);
               return byte < 0x20 || byte == 0x7F;
           });
}

} // namespace

std::uint32_t played_app(const Persona& persona) {
    // A CGameID: the app in its low 24 bits, then the type, 0 for an app.
    const bool app = ((persona.game_id >> 24U) & 0xFFU) == 0;
    return app ? static_cast<std::uint32_t>(persona.game_id & 0xFFFFFFU) : 0;
}

std::optional<std::string> join_line(const Persona& persona) {
    if (played_app(persona) == 0) {
        return std::nullopt;
    }
    const auto connect = persona.rich_presence.find("connect");
    if (connect != persona.rich_presence.end() && !connect->second.empty()) {
        return plain(connect->second) ? std::optional(connect->second) : std::nullopt;
    }
    if (persona.lobby != 0) {
        return "+connect_lobby " + std::to_string(persona.lobby);
    }
    return std::nullopt;
}

} // namespace fumarole::account
