#include "launch/prefix_update.h"

#include "launch/child_process.h"

#include <lucent/log.h>

#include <stdexcept>
#include <string>

namespace fumarole::launch {

void update_prefix_without_mscoree(const WineCommand& command) {
    lucent::info("launch", "prefix {}: updating for {} with mscoree off", command.prefix.string(),
                 command.wine.string());
    std::vector<std::pair<std::string, std::string>> environment = command.environment;
    // .NET's native image services start with the update's session and need mscoree.
    environment.emplace_back("WINEDLLOVERRIDES", "mshtml=;mscoree=;mscorsvw.exe=d");
    const int updated = run_and_wait(command.wine, {"wineboot", "-u"}, environment);
    const int ended = run_and_wait(command.wine.parent_path() / "wineserver", {"-w"}, environment);
    if (updated != 0 || ended != 0) {
        throw std::runtime_error("updating prefix " + command.prefix.string() +
                                 " failed: wineboot exited " + std::to_string(updated) +
                                 ", wineserver -w " + std::to_string(ended));
    }
}

} // namespace fumarole::launch
