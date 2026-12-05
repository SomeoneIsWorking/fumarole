#include "launch/child_process.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace fumarole::launch {

namespace {

// Exit status of a child whose exec failed, as shells report it.
constexpr int kExecFailed = 127;

} // namespace

int run_and_wait(const std::filesystem::path& program, std::vector<std::string> arguments,
                 const std::vector<std::pair<std::string, std::string>>& environment) {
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
        for (const auto& [name, value] : environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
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

} // namespace fumarole::launch
