#include "launch/process_group.h"

#include "launch/stop_catcher.h"

#include <lucent/log.h>

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace fumarole::launch {

namespace {

constexpr int kExecFailed = 127;
constexpr int kSignalBase = 128;
constexpr auto kStopGrace = std::chrono::seconds(5);

int exit_code(int status) {
    return WIFEXITED(status) ? WEXITSTATUS(status) : kSignalBase + WTERMSIG(status);
}

struct Argv {
    explicit Argv(const std::vector<std::string>& command) : words(command) {
        for (std::string& word : words) {
            pointers.push_back(word.data());
        }
        pointers.push_back(nullptr);
    }
    std::vector<std::string> words;
    std::vector<char*> pointers;
};

pid_t fork_exec(const std::vector<std::string>& command,
                const std::vector<std::pair<std::string, std::string>>& environment,
                const std::string* working_dir, bool own_group) {
    if (command.empty()) {
        throw std::runtime_error("no program to start");
    }
    Argv argv(command);
    pid_t child = ::fork();
    if (child < 0) {
        throw std::runtime_error("cannot start " + command.front() + ": " + std::strerror(errno));
    }
    if (child == 0) {
        if (own_group) {
            ::setpgid(0, 0);
        }
        reset_signals_for_exec();
        for (const auto& [name, value] : environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
        if (working_dir == nullptr || ::chdir(working_dir->c_str()) == 0) {
            ::execv(argv.pointers[0], argv.pointers.data());
        }
        ::_exit(kExecFailed);
    }
    if (own_group) {
        ::setpgid(child, child);
    }
    return child;
}

} // namespace

pid_t start_in_own_group(const std::vector<std::string>& command,
                         const std::vector<std::pair<std::string, std::string>>& environment) {
    return fork_exec(command, environment, nullptr, true);
}

pid_t start_child(const std::vector<std::string>& command,
                  const std::vector<std::pair<std::string, std::string>>& environment,
                  const std::string& working_dir) {
    return fork_exec(command, environment, &working_dir, false);
}

int wait_passing_stops(pid_t child, pid_t target, std::string_view what) {
    int status = 0;
    int stopped_with = 0;
    std::chrono::steady_clock::time_point stopped_at{};
    while (true) {
        pid_t waited = ::waitpid(child, &status, stopped_with == 0 ? 0 : WNOHANG);
        if (waited == child) {
            break;
        }
        if (waited < 0 && errno != EINTR) {
            throw std::runtime_error("waiting for " + std::string(what) +
                                     " failed: " + std::strerror(errno));
        }
        if (stopped_with == 0 && StopCatcher::signal() != 0) {
            stopped_with = StopCatcher::signal();
            stopped_at = std::chrono::steady_clock::now();
            lucent::info("launch", "stopped by signal {}; passing it to {}", stopped_with, what);
            ::kill(target, stopped_with);
        } else if (stopped_with != 0) {
            if (std::chrono::steady_clock::now() - stopped_at > kStopGrace) {
                lucent::warn("launch", "{} still running {} s after the stop; killing it", what,
                             std::chrono::duration_cast<std::chrono::seconds>(kStopGrace).count());
                ::kill(target, SIGKILL);
                stopped_at = std::chrono::steady_clock::now() + std::chrono::hours(1);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    return stopped_with != 0 ? kSignalBase + stopped_with : exit_code(status);
}

} // namespace fumarole::launch
