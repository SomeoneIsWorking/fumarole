#include "cli/app_cloud.h"

#include "cloud/save_locations.h"
#include "content/install_store.h"
#include "launch/wine_prefix.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <charconv>

namespace fumarole::cli {

namespace {

cloud::CloudPaths paths_for(const Config& config, std::uint32_t app_id, std::uint64_t steam_id,
                            const kv::Node& app_info,
                            const std::optional<content::InstallRecord>& record) {
    launch::WinePrefix prefix = launch::WinePrefix::shared(config.data_dir(), config.user_name());
    std::vector<cloud::SaveLocation> locations = cloud::save_locations(app_info, steam_id);
    for (const cloud::SaveLocation& location : locations) {
        lucent::info("cloud", "app {}: Auto-Cloud rule {}{} (platforms {:#x}{})", app_id,
                     location.cloud_prefix(), location.pattern, location.platforms,
                     location.recursive ? ", recursive" : "");
    }
    return cloud::CloudPaths(userdata::AppUserData(config.data_dir(), app_id).remote_dir(),
                             prefix.folders(record ? record->path : std::filesystem::path()),
                             std::move(locations));
}

std::uint64_t build_of(const std::optional<content::InstallRecord>& record) {
    std::uint64_t build = 0;
    if (record) {
        std::from_chars(record->build_id.data(), record->build_id.data() + record->build_id.size(),
                        build);
    }
    return build;
}

} // namespace

AppCloud::AppCloud(const Config& config, account::Session& session, std::uint32_t app_id,
                   const kv::Node& app_info)
    : AppCloud(config, session, app_id, app_info,
               content::InstallStore(config.data_dir()).load(app_id)) {
}

AppCloud::AppCloud(const Config& config, account::Session& session, std::uint32_t app_id,
                   const kv::Node& app_info, const std::optional<content::InstallRecord>& record)
    : session_(session), app_id_(app_id), build_id_(build_of(record)),
      launch_record_(userdata::AppUserData(config.data_dir(), app_id).launch_record()),
      service_(session), sync_(service_, app_id, userdata::AppUserData(config.data_dir(), app_id),
                               paths_for(config, app_id, session.steam_id(), app_info, record)) {
}

std::vector<cloud::PendingOperation> AppCloud::signal_launch_intent() {
    std::vector<cloud::PendingOperation> pending = service_.signal_launch_intent(app_id_);
    launch_record_.save(session_.client_instance_id());
    lucent::info("cloud", "app {}: launch intent sent, {} pending operations elsewhere", app_id_,
                 pending.size());
    for (const cloud::PendingOperation& operation : pending) {
        lucent::warn("cloud", "app {}: machine {} has pending operation {} (updated {})", app_id_,
                     operation.machine_name, operation.operation, operation.updated);
    }
    return pending;
}

cloud::SyncReport AppCloud::sync(const CloudRequest& request) {
    return sync_.sync(cloud::SyncOptions{request.upload, request.keep, build_id_});
}

void AppCloud::signal_exit_sync_done(const cloud::SyncReport& report) {
    service_.signal_exit_sync_done(app_id_, report.uploads_completed, report.uploads_required);
    launch_record_.clear();
    lucent::info("cloud", "app {}: exit sync done sent (uploads required {}, completed {})",
                 app_id_, report.uploads_required, report.uploads_completed);
}

std::string conflicts_json(std::uint32_t app_id, const cloud::SyncReport& report) {
    std::string out = "{\"app_id\":" + std::to_string(app_id) + ",\"cloud_conflicts\":[";
    for (size_t i = 0; i < report.conflicts.size(); ++i) {
        const cloud::Conflict& conflict = report.conflicts[i];
        out += i == 0 ? "" : ",";
        out += "{\"path\":" + lucent::text::json_quote(conflict.path) +
               ",\"local_time\":" + std::to_string(conflict.local_time) +
               ",\"cloud_time\":" + std::to_string(conflict.cloud_time) + "}";
    }
    out += "]}";
    return out;
}

std::optional<cloud::Keep> parse_keep(std::string_view text) {
    if (text == "local") {
        return cloud::Keep::kLocal;
    }
    if (text == "cloud") {
        return cloud::Keep::kCloud;
    }
    return std::nullopt;
}

} // namespace fumarole::cli
