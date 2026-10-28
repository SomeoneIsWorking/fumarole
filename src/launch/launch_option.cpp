#include "launch/launch_option.h"

#include <charconv>
#include <cstdint>
#include <limits>

namespace fumarole::launch {

namespace {

constexpr int kUntyped = std::numeric_limits<int>::max();

// default 0, optionN N, anything else last.
int type_rank(std::string_view type) {
    if (type == "default") {
        return 0;
    }
    constexpr std::string_view kOption = "option";
    int number = 0;
    if (type.starts_with(kOption)) {
        std::string_view digits = type.substr(kOption.size());
        auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
        if (ec == std::errc() && ptr == digits.data() + digits.size() && number > 0) {
            return number;
        }
    }
    return kUntyped;
}

bool owns_required_dlc(std::string_view list, const account::Licences& licences) {
    size_t start = 0;
    while (start < list.size()) {
        size_t end = list.find(',', start);
        if (end == std::string_view::npos) {
            end = list.size();
        }
        std::string_view id = list.substr(start, end - start);
        std::uint32_t app = 0;
        auto [ptr, ec] = std::from_chars(id.data(), id.data() + id.size(), app);
        if (ec != std::errc() || ptr != id.data() + id.size() || !licences.owns(app)) {
            return false;
        }
        start = end + 1;
    }
    return true;
}

bool applies(const kv::Node& entry, const content::Platform& platform,
             const account::Licences& licences) {
    return !entry.text("executable").empty() && content::targets(entry, platform) &&
           entry.text("config/betakey").empty() && entry.text("config/steamdeck") != "1" &&
           owns_required_dlc(entry.text("config/ownsdlc"), licences);
}

} // namespace

std::optional<LaunchOption> choose_launch_option(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const account::Licences& licences) {
    const kv::Node* launch = app_info.path("config/launch");
    if (launch == nullptr) {
        return std::nullopt;
    }
    const kv::Node* best = nullptr;
    int best_rank = 0;
    for (const kv::Node& entry : launch->children) {
        if (!applies(entry, platform, licences)) {
            continue;
        }
        int rank = type_rank(entry.text("type"));
        if (best == nullptr || rank < best_rank) {
            best = &entry;
            best_rank = rank;
        }
    }
    if (best == nullptr) {
        return std::nullopt;
    }
    return LaunchOption{best->key, std::string(best->text("executable")),
                        std::string(best->text("arguments")), std::string(best->text("workingdir")),
                        std::string(best->text("description"))};
}

} // namespace fumarole::launch
