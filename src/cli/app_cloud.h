#pragma once

#include "account/session.h"
#include "cloud/cloud_sync.h"
#include "cloud/launch_record.h"
#include "config/config.h"
#include "content/install_store.h"
#include "kv/key_values.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::cli {

struct CloudRequest {
    // Upload local changes and mirror deletes, as Steam does; `--no-cloud-upload` turns it off.
    bool upload = true;
    std::optional<cloud::Keep> keep;
};

// One app's Steam Cloud for a signed-in session, composed for this machine: its files in the
// local store and in the app's Wine prefix, the launch and exit signals, and the sync.
class AppCloud {
  public:
    // `record` is the build whose folder holds game-relative saves, if fumarole installed one.
    AppCloud(const Config& config, account::Session& session, std::uint32_t app_id,
             const kv::Node& app_info, const std::optional<content::InstallRecord>& record);

    // Other machines' pending work on the app, logged; remembers this client instance for the
    // exit sync.
    std::vector<cloud::PendingOperation> signal_launch_intent();
    // `after_session`: the game has just exited (`cloud::SyncOptions::after_session`).
    cloud::SyncReport sync(const CloudRequest& request, bool after_session);
    // After the game exited: the post-exit sync is done; forgets the launch's client instance.
    void signal_exit_sync_done(const cloud::SyncReport& report);

  private:
    account::Session& session_;
    std::uint32_t app_id_;
    std::uint64_t build_id_ = 0;
    cloud::LaunchRecord launch_record_;
    cloud::CloudService service_;
    cloud::CloudSync sync_;
};

// The JSON a caller (openSU) reads when a sync stopped on conflicts.
std::string conflicts_json(std::uint32_t app_id, const cloud::SyncReport& report);

std::optional<cloud::Keep> parse_keep(std::string_view text);

} // namespace fumarole::cli
