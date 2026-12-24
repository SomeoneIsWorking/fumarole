#include "launch/native_launch.h"

#include "launch/launcher_contract.h"
#include "launch/process_group.h"
#include "launch/steam_host.h"
#include "launch/stop_catcher.h"
#include "launch/wine_launch.h"

#include <lucent/log.h>
#include <lucent/platform.h>

#include <stdexcept>

namespace fumarole::launch {

namespace {

std::filesystem::path install_relative(const std::filesystem::path& install,
                                       std::string_view relative) {
    std::string portable(relative);
    for (char& c : portable) {
        if (c == '\\') {
            c = '/';
        }
    }
    while (!portable.empty() && portable.back() == '/') {
        portable.pop_back();
    }
    return (install / portable).lexically_normal();
}

} // namespace

std::string native_os() {
#if defined(__APPLE__)
    return "macos";
#elif defined(__linux__) && !defined(__ANDROID__)
    return "linux";
#else
    return {};
#endif
}

bool launches_here(std::string_view os) {
    return os == "windows" || (!native_os().empty() && os == native_os());
}

NativeLauncher::NativeLauncher(const Config& config)
    : config_dir_(config.config_dir()), data_dir_(config.data_dir()),
      native_binaries_dir_(config.native_binaries_dir()) {
}

NativeCommand NativeLauncher::prepare(const content::InstallRecord& record,
                                      const LaunchOption& option,
                                      const NativeLaunchRequest& request) const {
    NativeCommand command;
    command.app_id = record.app_id;
    const std::filesystem::path named = install_relative(record.path, option.executable);
    if (!std::filesystem::exists(named)) {
        throw std::runtime_error("launch option " + option.key + " names " + option.executable +
                                 ", which is not in " + record.path.string());
    }
    command.executable = game_executable(named);
    command.working_dir = option.working_dir.empty()
                              ? named.parent_path()
                              : install_relative(record.path, option.working_dir);

    SteamHostSetup host = steam_host_setup(native_binaries_dir_, data_dir_, record.app_id);
    std::optional<std::filesystem::path> self = lucent::platform::executable_path();
    if (!self) {
        throw std::runtime_error("cannot find fumarole's own executable to run steam-host");
    }
    command.program = *self;

    command.log = std::filesystem::absolute(
        request.log.value_or(data_dir_ / "logs" / (std::to_string(record.app_id) + ".log")));
    std::filesystem::create_directories(command.log.parent_path());

    command.arguments = {"steam-host"};
    command.arguments.insert(command.arguments.end(), host.options.begin(), host.options.end());
    command.arguments.push_back("--");
    command.arguments.push_back(command.executable.string());
    for (std::string& argument : split_command_line(option.arguments)) {
        command.arguments.push_back(std::move(argument));
    }
    command.arguments.insert(command.arguments.end(), request.extra_arguments.begin(),
                             request.extra_arguments.end());

    const std::string app = std::to_string(record.app_id);
    command.environment = {
        {"FUMAROLE_CONFIG_DIR", std::filesystem::absolute(config_dir_).string()},
        {"FUMAROLE_DATA_DIR", std::filesystem::absolute(data_dir_).string()},
        {"SteamAppId", app},
        {"SteamGameId", app},
        {kLogFileVariable, command.log.string()},
        {kAppInstallDirVariable, std::filesystem::absolute(record.path).string()},
        {kAppBuildIdVariable, record.build_id},
    };
    command.environment.insert(command.environment.end(), host.environment.begin(),
                               host.environment.end());
    return command;
}

int NativeLauncher::run(const NativeCommand& command) {
    std::vector<std::string> argv = command.arguments;
    argv.insert(argv.begin(), command.program.string());
    StopCatcher catcher;
    pid_t child = start_child(argv, command.environment, command.working_dir.string());
    lucent::info("launch", "app {}: steam-host running as pid {}", command.app_id, child);
    int code = wait_passing_stops(child, child, "steam-host");
    lucent::info("launch", "app {}: exited with {}", command.app_id, code);
    return code;
}

} // namespace fumarole::launch
