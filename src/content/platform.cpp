#include "content/platform.h"

#include <algorithm>

namespace fumarole::content {

std::string host_os() {
#if defined(__APPLE__)
    return "macos";
#elif defined(_WIN32) || defined(__ANDROID__)
    return "windows";
#else
    return "linux";
#endif
}

bool names_os(std::string_view oslist, std::string_view os) {
    std::size_t start = 0;
    while (start <= oslist.size()) {
        const std::size_t end = std::min(oslist.find(',', start), oslist.size());
        if (oslist.substr(start, end - start) == os) {
            return true;
        }
        start = end + 1;
    }
    return false;
}

bool targets(const kv::Node& entry, const Platform& platform) {
    std::string_view oslist = entry.text("config/oslist");
    if (!oslist.empty() && !names_os(oslist, platform.os)) {
        return false;
    }
    const std::string_view realm = entry.text("config/realm");
    if (!realm.empty() && realm != "steamglobal") {
        return false;
    }
    std::string_view arch = entry.text("config/osarch");
    return arch.empty() || arch == platform.arch;
}

} // namespace fumarole::content
