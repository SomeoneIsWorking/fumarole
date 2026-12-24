#include "launch/launch_option.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <utility>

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

bool owns_required_dlc(std::string_view list, const Owns& owns) {
    size_t start = 0;
    while (start < list.size()) {
        size_t end = list.find(',', start);
        if (end == std::string_view::npos) {
            end = list.size();
        }
        std::string_view id = list.substr(start, end - start);
        std::uint32_t app = 0;
        auto [ptr, ec] = std::from_chars(id.data(), id.data() + id.size(), app);
        if (ec != std::errc() || ptr != id.data() + id.size() || !owns(app)) {
            return false;
        }
        start = end + 1;
    }
    return true;
}

bool applies(const kv::Node& entry, const content::Platform& platform, const Owns& owns) {
    return !entry.text("executable").empty() && content::targets(entry, platform) &&
           entry.text("config/betakey").empty() && entry.text("config/steamdeck") != "1" &&
           owns_required_dlc(entry.text("config/ownsdlc"), owns);
}

// The entries that apply, best type first, each type in key order.
std::vector<std::pair<int, LaunchOption>>
ranked_options(const kv::Node& app_info, const content::Platform& platform, const Owns& owns) {
    std::vector<std::pair<int, LaunchOption>> options;
    const kv::Node* launch = app_info.path("config/launch");
    if (launch == nullptr) {
        return options;
    }
    for (const kv::Node& entry : launch->children) {
        if (applies(entry, platform, owns)) {
            options.emplace_back(type_rank(entry.text("type")),
                                 LaunchOption{entry.key, std::string(entry.text("executable")),
                                              std::string(entry.text("arguments")),
                                              std::string(entry.text("workingdir")),
                                              std::string(entry.text("description"))});
        }
    }
    std::ranges::stable_sort(options, {}, &std::pair<int, LaunchOption>::first);
    return options;
}

} // namespace

std::optional<LaunchOption> choose_launch_option(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const Owns& owns) {
    std::vector<std::pair<int, LaunchOption>> options = ranked_options(app_info, platform, owns);
    if (options.empty()) {
        return std::nullopt;
    }
    return std::move(options.front().second);
}

std::vector<LaunchOption> offered_launch_options(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const Owns& owns) {
    std::vector<std::pair<int, LaunchOption>> ranked = ranked_options(app_info, platform, owns);
    std::vector<LaunchOption> offered;
    if (ranked.empty()) {
        return offered;
    }
    const LaunchOption chosen = ranked.front().second;
    const auto another_program = [&chosen](const LaunchOption& option) {
        return !option.description.empty() && option.executable != chosen.executable;
    };
    for (auto& [rank, option] : ranked) {
        if (rank != kUntyped) {
            offered.push_back(std::move(option));
        } else if (another_program(option)) {
            if (offered.empty()) {
                offered.push_back(chosen);
            }
            offered.push_back(std::move(option));
        }
    }
    return offered;
}

} // namespace fumarole::launch
