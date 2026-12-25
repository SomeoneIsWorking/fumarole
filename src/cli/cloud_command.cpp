#include "cli/cloud_command.h"

#include "account/product_info.h"
#include "account/session.h"
#include "account/stored_sign_in.h"
#include "cli/arguments.h"
#include "cli/installs_here.h"
#include "cloud/cloud_backup.h"
#include "cloud/cloud_service.h"
#include "cm/client.h"
#include "userdata/app_user_data.h"

#include <cstdio>
#include <string_view>

namespace fumarole::cli {

std::optional<CloudArguments> parse_cloud(int argc, char** argv) {
    if (argc < 3) {
        return std::nullopt;
    }
    CloudArguments arguments;
    std::optional<std::uint32_t> app_id = parse_app_id(argv[2]);
    if (!app_id) {
        return std::nullopt;
    }
    arguments.app_id = *app_id;
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--no-cloud-upload") {
            arguments.request.upload = false;
        } else if (flag == "--exited") {
            arguments.exited = true;
        } else if (flag == "--json") {
            arguments.json = true;
        } else if (flag == "--keep" && i + 1 < argc) {
            arguments.request.keep = parse_keep(argv[++i]);
            if (!arguments.request.keep) {
                return std::nullopt;
            }
        } else if (flag == "--backup" && i + 1 < argc && argc == 5) {
            arguments.backup = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

int cloud_files(const Config& config, const CloudArguments& arguments) {
    const account::StoredSignIn sign_in(config.config_dir());
    cm::Client client;
    // After the game, continue the client instance that signalled its launch.
    std::uint64_t instance =
        arguments.exited
            ? cloud::LaunchRecord(
                  userdata::AppUserData(config.data_dir(), arguments.app_id).launch_record())
                  .load()
                  .value_or(0)
            : 0;
    account::Session session(client, sign_in, instance);
    if (arguments.backup) {
        cloud::CloudService service(session);
        cloud::back_up(service, arguments.app_id, *arguments.backup);
        return 0;
    }
    return sync_cloud(config, arguments, session);
}

int sync_cloud(const Config& config, const CloudArguments& arguments, account::Session& session) {
    kv::Node info = account::ProductInfo(session.client()).app(arguments.app_id);
    AppCloud cloud(config, session, arguments.app_id, info,
                   installs_here(config).load(arguments.app_id, arguments.os));
    cloud::SyncReport report = cloud.sync(arguments.request, arguments.exited);
    if (!report.conflicts.empty()) {
        if (arguments.json) {
            std::printf("%s\n", conflicts_json(arguments.app_id, report).c_str());
        }
        return kConflictStatus;
    }
    if (arguments.exited) {
        cloud.signal_exit_sync_done(report);
    }
    return 0;
}

} // namespace fumarole::cli
