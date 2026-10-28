#include "account/dlc.h"

#include <charconv>
#include <map>

namespace fumarole::account {

std::vector<Dlc> app_dlc(ProductInfo& product_info, const kv::Node& app, const Licences& licences) {
    std::vector<std::uint32_t> listed;
    std::string_view list = app.text("extended/listofdlc");
    while (!list.empty()) {
        std::size_t comma = list.find(',');
        std::string_view item = list.substr(0, comma);
        std::uint32_t id = 0;
        auto [ptr, ec] = std::from_chars(item.data(), item.data() + item.size(), id);
        if (ec == std::errc() && id != 0) {
            listed.push_back(id);
        }
        list = comma == std::string_view::npos ? std::string_view() : list.substr(comma + 1);
    }
    std::vector<Dlc> out;
    if (listed.empty()) {
        return out;
    }
    std::map<std::uint32_t, kv::Node> infos = product_info.apps(listed);
    for (std::uint32_t id : listed) {
        auto info = infos.find(id);
        if (info == infos.end()) {
            continue;
        }
        Dlc dlc;
        dlc.app_id = id;
        dlc.name = std::string(info->second.text("common/name"));
        dlc.available = info->second.text("common/releasestate") == "released";
        dlc.owned = licences.owns(id);
        out.push_back(std::move(dlc));
    }
    return out;
}

} // namespace fumarole::account
