#include "content/steam_client.h"

#ifdef __APPLE__
#include <libproc.h>

#include <vector>
#endif

#include <algorithm>
#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace fumarole::content {

#ifdef __APPLE__

bool steam_client_running() {
    std::vector<pid_t> pids(static_cast<std::size_t>(std::max(::proc_listallpids(nullptr, 0), 0)));
    const int count =
        ::proc_listallpids(pids.data(), static_cast<int>(pids.size() * sizeof(pid_t)));
    pids.resize(static_cast<std::size_t>(std::max(count, 0)));
    return std::ranges::any_of(pids, [](pid_t pid) {
        std::array<char, PROC_PIDPATHINFO_MAXSIZE> path{};
        return ::proc_pidpath(pid, path.data(), path.size()) > 0 &&
               std::filesystem::path(path.data()).filename() == "steam_osx";
    });
}

#else

bool steam_client_running() {
    // What Linux appends once Steam's own update has replaced the running binary.
    constexpr std::string_view kDeleted = " (deleted)";
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator("/proc", error)) {
        // Another user's processes cannot be read, nor can one that has just ended.
        std::string name =
            std::filesystem::read_symlink(entry.path() / "exe", error).filename().string();
        if (name.ends_with(kDeleted)) {
            name.resize(name.size() - kDeleted.size());
        }
        if (name == "steam") {
            return true;
        }
    }
    return false;
}

#endif

} // namespace fumarole::content
