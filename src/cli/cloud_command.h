#pragma once

#include "cli/app_cloud.h"
#include "config/config.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

// `cloud`: one app's Steam Cloud synced with this machine, or backed up whole.
namespace fumarole::cli {

// Exit status when cloud conflicts stopped a sync or a launch.
inline constexpr int kConflictStatus = 3;

struct CloudArguments {
    std::uint32_t app_id = 0;
    // The build whose folder holds game-relative saves; empty is the preferred build.
    std::string os;
    CloudRequest request;
    std::optional<std::filesystem::path> backup;
    // The game has exited: signal the exit sync as Steam does.
    bool exited = false;
    bool json = false;
};

// `<appid> [--no-cloud-upload] [--keep local|cloud] [--exited] [--json] | --backup DIR`.
std::optional<CloudArguments> parse_cloud(int argc, char** argv);

// The app's Steam Cloud synced with this machine, or with `--backup DIR` copied whole into DIR.
// Exit status kConflictStatus when conflicts stopped the sync.
int cloud_files(const Config& config, const CloudArguments& arguments);
// The same sync, without a backup, on a logon the caller holds.
int sync_cloud(const Config& config, const CloudArguments& arguments, account::Session& session);

} // namespace fumarole::cli
