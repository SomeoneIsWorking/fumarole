#include "cli/prefix_command.h"

#include "cli/arguments.h"
#include "launch/prefix_session.h"

#include <filesystem>
#include <string_view>

namespace fumarole::cli {

std::optional<PrefixArguments> parse_prefix(int argc, char** argv) {
    if (argc < 4 || !parse_app_id(argv[3])) {
        return std::nullopt;
    }
    PrefixArguments arguments;
    const std::string_view verb(argv[2]);
    if (verb != "start" && verb != "stop") {
        return std::nullopt;
    }
    arguments.start = verb == "start";
    for (int i = 4; i < argc; ++i) {
        std::string_view flag(argv[i]);
        if (flag == "--os" && i + 1 < argc && std::string_view(argv[i + 1]) == "windows") {
            ++i;
        } else if (flag == "--wine" && i + 1 < argc) {
            arguments.request.wine = std::filesystem::path(argv[++i]);
        } else if (flag == "--wrapper" && i + 1 < argc) {
            arguments.request.wrapper = std::filesystem::path(argv[++i]);
        } else {
            return std::nullopt;
        }
    }
    return arguments;
}

int prefix(const Config& config, const PrefixArguments& arguments) {
    const launch::WineLauncher launcher(config);
    if (arguments.start) {
        launch::start_prefix_session(launcher.prefix_session(arguments.request));
    } else {
        launch::stop_prefix_session(launcher.prefix_command(arguments.request));
    }
    return 0;
}

} // namespace fumarole::cli
