#include "content/depots.h"

#include <lucent/log.h>

#include <charconv>

namespace fumarole::content {

namespace {

template <class Number> bool parse_number(std::string_view text, Number& value) {
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    return !text.empty() && ec == std::errc() && ptr == text.data() + text.size();
}

bool matches(const kv::Node& depot, const Platform& platform) {
    if (!targets(depot, platform)) {
        return false;
    }
    std::string_view language = depot.text("config/language");
    if (!language.empty() && language != platform.language) {
        return false;
    }
    return depot.text("config/lowviolence") != "1";
}

} // namespace

std::vector<DepotChoice> select_depots(const kv::Node& app_info, const Platform& platform,
                                       const account::Licences& licences) {
    std::uint32_t app_id = 0;
    parse_number(app_info.text("appid"), app_id);
    std::vector<DepotChoice> out;
    const kv::Node* depots = app_info.find("depots");
    if (depots == nullptr) {
        return out;
    }
    for (const kv::Node& depot : depots->children) {
        DepotChoice choice;
        if (depot.children.empty() || !parse_number(depot.key, choice.depot_id) ||
            !matches(depot, platform)) {
            continue;
        }
        if (!depot.text("sharedinstall").empty()) {
            lucent::info("depots", "depot {} is a shared install (redistributable), skipped",
                         choice.depot_id);
            continue;
        }
        if (!licences.owns_depot(choice.depot_id) && !licences.owns(choice.depot_id)) {
            lucent::info("depots", "depot {} is not granted by the account's licences, skipped",
                         choice.depot_id);
            continue;
        }
        const kv::Node* manifest = depot.path("manifests/public");
        if (manifest == nullptr) {
            lucent::info("depots", "depot {} has no public manifest, skipped", choice.depot_id);
            continue;
        }
        // Older app info gives the gid as the branch's value, newer as a gid/size block.
        std::string_view gid = manifest->children.empty() ? manifest->value : manifest->text("gid");
        if (!parse_number(gid, choice.manifest_id)) {
            continue;
        }
        parse_number(manifest->text("size"), choice.size);
        choice.key_app_id = app_id;
        parse_number(depot.text("depotfromapp"), choice.key_app_id);
        out.push_back(choice);
    }
    return out;
}

std::vector<SharedDepot> shared_depots(const kv::Node& app_info, const Platform& platform) {
    std::vector<SharedDepot> out;
    const kv::Node* depots = app_info.find("depots");
    if (depots == nullptr) {
        return out;
    }
    for (const kv::Node& depot : depots->children) {
        SharedDepot shared;
        if (depot.text("sharedinstall").empty() || !parse_number(depot.key, shared.depot_id) ||
            !parse_number(depot.text("depotfromapp"), shared.app_id) || !targets(depot, platform)) {
            continue;
        }
        out.push_back(shared);
    }
    return out;
}

} // namespace fumarole::content
