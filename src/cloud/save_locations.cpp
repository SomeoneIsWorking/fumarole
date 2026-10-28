#include "cloud/save_locations.h"

#include <lucent/text.h>

#include <string_view>
#include <utility>

namespace fumarole::cloud {

namespace {

constexpr std::uint64_t kAccountIdMask = 0xFFFFFFFFULL;

std::uint32_t platform_bit(std::string_view name) {
    if (lucent::text::ascii_iequals(name, "all")) {
        return kPlatformAll;
    }
    if (lucent::text::ascii_iequals(name, "windows")) {
        return kPlatformWindows;
    }
    if (lucent::text::ascii_iequals(name, "macos")) {
        return 1U << 1U;
    }
    if (lucent::text::ascii_iequals(name, "linux")) {
        return 1U << 3U;
    }
    return 0;
}

void replace_all(std::string& text, std::string_view token, const std::string& value) {
    for (size_t at = text.find(token); at != std::string::npos;
         at = text.find(token, at + value.size())) {
        text.replace(at, token.size(), value);
    }
}

// Backslashes to '/', and no empty or "." components.
std::string normalized(std::string_view path) {
    std::string out;
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find_first_of("/\\", start);
        if (end == std::string_view::npos) {
            end = path.size();
        }
        std::string_view part = path.substr(start, end - start);
        if (!part.empty() && part != ".") {
            out += out.empty() ? "" : "/";
            out += part;
        }
        start = end + 1;
    }
    return out;
}

} // namespace

std::string SaveLocation::cloud_prefix() const {
    return "%" + root + "%" + (path.empty() ? "" : path + "/");
}

std::vector<SaveLocation> save_locations(const kv::Node& app, std::uint64_t steam_id) {
    std::vector<SaveLocation> locations;
    const kv::Node* savefiles = app.path("ufs/savefiles");
    if (savefiles == nullptr) {
        return locations;
    }
    for (const kv::Node& entry : savefiles->children) {
        SaveLocation location;
        location.root = std::string(entry.text("root"));
        // App info spells it either way; cloud paths use `%GameInstall%`.
        if (lucent::text::ascii_iequals(location.root, "gameinstall")) {
            location.root = "GameInstall";
        }
        location.path = normalized(entry.text("path"));
        replace_all(location.path, "{64BitSteamID}", std::to_string(steam_id));
        replace_all(location.path, "{Steam3AccountID}", std::to_string(steam_id & kAccountIdMask));
        location.pattern = std::string(entry.text("pattern"));
        location.recursive = entry.text("recursive") == "1";
        if (const kv::Node* platforms = entry.find("platforms");
            platforms != nullptr && !platforms->children.empty()) {
            location.platforms = 0;
            for (const kv::Node& platform : platforms->children) {
                location.platforms |= platform_bit(platform.value);
            }
        }
        if (!location.root.empty() && !location.pattern.empty()) {
            locations.push_back(std::move(location));
        }
    }
    return locations;
}

} // namespace fumarole::cloud
