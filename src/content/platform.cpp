#include "content/platform.h"

namespace fumarole::content {

namespace {

bool list_contains(std::string_view list, std::string_view wanted) {
    size_t start = 0;
    while (start <= list.size()) {
        size_t end = list.find(',', start);
        if (end == std::string_view::npos) {
            end = list.size();
        }
        if (list.substr(start, end - start) == wanted) {
            return true;
        }
        start = end + 1;
    }
    return false;
}

} // namespace

std::string host_os() {
#if defined(__APPLE__)
    return "macos";
#elif defined(_WIN32)
    return "windows";
#else
    return "linux";
#endif
}

bool targets(const kv::Node& entry, const Platform& platform) {
    std::string_view oslist = entry.text("config/oslist");
    if (!oslist.empty() && !list_contains(oslist, platform.os)) {
        return false;
    }
    std::string_view arch = entry.text("config/osarch");
    return arch.empty() || arch == platform.arch;
}

} // namespace fumarole::content
