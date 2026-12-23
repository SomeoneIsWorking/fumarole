#include "launch/prefix_update.h"

#include "launch/child_process.h"

#include <lucent/log.h>

#include <stdexcept>
#include <string>

namespace fumarole::launch {

void update_prefix(const WineCommand& command, bool microsoft_mscoree) {
    lucent::info("launch", "prefix {}: updating for {}{}", command.prefix.string(),
                 command.wine.string(), microsoft_mscoree ? " with mscoree off" : "");
    std::vector<std::pair<std::string, std::string>> environment = command.environment;
    if (microsoft_mscoree) {
        // .NET's native image services start with the update's session and need mscoree.
        environment.emplace_back("WINEDLLOVERRIDES", "mshtml=;mscoree=;mscorsvw.exe=d");
    }
    // Wine's start updates a prefix that needs it; `-u` would do it a second time.
    const int updated = run_and_wait(command.wine, {"wineboot"}, environment);
    const int ended = run_and_wait(command.wine.parent_path() / "wineserver", {"-w"}, environment);
    if (updated != 0 || ended != 0) {
        throw std::runtime_error("updating prefix " + command.prefix.string() +
                                 " failed: wineboot exited " + std::to_string(updated) +
                                 ", wineserver -w " + std::to_string(ended));
    }
}

} // namespace fumarole::launch
