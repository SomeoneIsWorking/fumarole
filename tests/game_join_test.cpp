// The way into a friend's game, from made-up personas.
#include "account/game_join.h"

#include <cstdio>
#include <optional>
#include <string>

namespace {

using fumarole::account::join_line;
using fumarole::account::Persona;
using fumarole::account::played_app;

constexpr std::uint64_t kApp = 480;
constexpr std::uint64_t kShortcut = 0x8000000002000000ULL;

Persona playing(std::uint64_t game, const std::string& connect, std::uint64_t lobby) {
    Persona persona;
    persona.game_id = game;
    persona.lobby = lobby;
    if (!connect.empty()) {
        persona.rich_presence["connect"] = connect;
    }
    return persona;
}

bool check(bool holds, const char* what) {
    if (!holds) {
        std::fprintf(stderr, "failed: %s\n", what);
    }
    return holds;
}

} // namespace

int main() {
    bool good = check(played_app(playing(kApp, "", 0)) == kApp, "an app's id");
    good &= check(played_app(playing(kShortcut, "", 0)) == 0, "a shortcut is no app");
    good &= check(join_line(playing(kApp, "+connect 10.0.0.1", 7)) == "+connect 10.0.0.1",
                  "the connect value goes before the lobby");
    good &= check(join_line(playing(kApp, "", 7)) == "+connect_lobby 7", "a lobby");
    good &= check(!join_line(playing(kApp, "", 0)), "no way in");
    good &= check(!join_line(playing(0, "+connect 10.0.0.1", 7)), "no game");
    good &= check(!join_line(playing(kApp, "a\nb", 0)), "control characters");
    good &= check(!join_line(playing(kApp, std::string(257, 'a'), 0)), "longer than Steam's limit");
    return good ? 0 : 1;
}
