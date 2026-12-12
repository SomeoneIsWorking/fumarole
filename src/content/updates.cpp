#include "content/updates.h"

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace fumarole::content {

namespace {

// The public manifest `app_info` names for `depot_id`; nothing when it names none.
std::optional<std::uint64_t> public_manifest(const kv::Node& app_info, std::uint32_t depot_id) {
    const kv::Node* manifest =
        app_info.path("depots/" + std::to_string(depot_id) + "/manifests/public");
    if (manifest == nullptr) {
        return std::nullopt;
    }
    // Older app info gives the gid as the branch's value, newer as a gid/size block.
    const std::string_view gid =
        manifest->children.empty() ? manifest->value : manifest->text("gid");
    std::uint64_t id = 0;
    const auto [end, error] = std::from_chars(gid.data(), gid.data() + gid.size(), id);
    if (error != std::errc{} || end != gid.data() + gid.size()) {
        return std::nullopt;
    }
    return id;
}

} // namespace

bool behind(std::span<const InstalledDepot> depots, const kv::Node& app_info) {
    for (const InstalledDepot& depot : depots) {
        const std::optional<std::uint64_t> latest = public_manifest(app_info, depot.depot_id);
        if (latest && *latest != depot.manifest_id) {
            return true;
        }
    }
    return false;
}

std::string latest_build(const kv::Node& app_info) {
    return std::string(app_info.text("depots/branches/public/buildid"));
}

} // namespace fumarole::content
