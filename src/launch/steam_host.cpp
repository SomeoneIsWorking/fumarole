#include "launch/steam_host.h"

namespace fumarole::launch {

bool parse_steam_host(const std::vector<std::string>& words, SteamHostRequest& request) {
    std::size_t i = 0;
    for (; i < words.size(); ++i) {
        const std::string& word = words[i];
        if (word == "--") {
            ++i;
            break;
        }
        if (i + 1 >= words.size()) {
            return false;
        }
        if (word == "--steam-dir") {
            request.steam_dir = words[++i];
        } else if (word == "--home") {
            request.home = words[++i];
        } else {
            return false;
        }
    }
    request.game.assign(words.begin() + static_cast<std::ptrdiff_t>(i), words.end());
    return !request.steam_dir.empty() && !request.game.empty();
}

} // namespace fumarole::launch
