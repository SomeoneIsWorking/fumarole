#include "launch/prefix_update.h"

#include <lucent/log.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::launch {

namespace {

constexpr int kExecFailed = 127;

// Runs `program arguments` with `command`'s environment, overrides replaced, and waits for it.
int run_and_wait(const WineCommand& command, const std::filesystem::path& program,
                 std::vector<std::string> arguments) {
    std::string path = program.string();
    std::vector<char*> argv{path.data()};
    for (std::string& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    pid_t child = ::fork();
    if (child < 0) {
        throw std::runtime_error("cannot run " + path + ": " + std::strerror(errno));
    }
    if (child == 0) {
        for (const auto& [name, value] : command.environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
        ::setenv("WINEDLLOVERRIDES", "mshtml=;mscoree=", 1);
        ::execv(path.c_str(), argv.data());
        ::_exit(kExecFailed);
    }
    int status = 0;
    while (::waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) {
            throw std::runtime_error("waiting for " + path + " failed: " + std::strerror(errno));
        }
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

} // namespace

void update_prefix_without_mscoree(const WineCommand& command) {
    lucent::info("launch", "prefix {}: updating for {} with mscoree off", command.prefix.string(),
                 command.wine.string());
    const int updated = run_and_wait(command, command.wine, {"wineboot", "-u"});
    const int ended = run_and_wait(command, command.wine.parent_path() / "wineserver", {"-w"});
    if (updated != 0 || ended != 0) {
        throw std::runtime_error("updating prefix " + command.prefix.string() +
                                 " failed: wineboot exited " + std::to_string(updated) +
                                 ", wineserver -w " + std::to_string(ended));
    }
}

} // namespace fumarole::launch
