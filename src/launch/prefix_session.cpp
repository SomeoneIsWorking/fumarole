#include "launch/prefix_session.h"

#include "launch/child_process.h"
#include "launch/launcher_contract.h"
#include "launch/stop_catcher.h"

#include <lucent/log.h>

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::launch {

namespace {

// A new prefix's first start (wineboot, wine-mono) can take minutes on slow storage.
constexpr auto kStartTimeout = std::chrono::minutes(5);
constexpr int kPollMilliseconds = 1000;
// Exit status of a child whose exec failed, as shells report it.
constexpr int kExecFailed = 127;

std::filesystem::path wineserver_of(const WineCommand& command) {
    std::filesystem::path wineserver = command.wine.parent_path() / "wineserver";
    std::error_code error;
    if (!std::filesystem::exists(wineserver, error)) {
        throw std::runtime_error("no wineserver beside " + command.wine.string());
    }
    return wineserver;
}

// The holder, with its stdout on `ready_pipe` and its stderr appended to the prefix log.
pid_t spawn_holder(const WineCommand& command, int ready_pipe) {
    std::string program = command.wrapper.value_or(command.wine).string();
    std::vector<std::string> arguments = command.arguments;
    std::vector<char*> argv{program.data()};
    for (std::string& argument : arguments) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);
    const pid_t child = ::fork();
    if (child < 0) {
        throw std::runtime_error(std::string("cannot start Wine: ") + std::strerror(errno));
    }
    if (child == 0) {
        reset_signals_for_exec();
        for (const auto& [name, value] : command.environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
        const int log =
            ::open(command.log.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        const int null = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (log < 0 || null < 0 || ::dup2(null, STDIN_FILENO) < 0 ||
            ::dup2(ready_pipe, STDOUT_FILENO) < 0 || ::dup2(log, STDERR_FILENO) < 0 ||
            ::chdir(command.working_dir.c_str()) != 0) {
            ::_exit(kExecFailed);
        }
        ::execv(program.c_str(), argv.data());
        ::_exit(kExecFailed);
    }
    return child;
}

} // namespace

void start_prefix_session(const WineCommand& command) {
    int fds[2];
    if (::pipe(fds) != 0) {
        throw std::runtime_error(std::string("cannot make a pipe: ") + std::strerror(errno));
    }
    ::fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    pid_t holder = 0;
    try {
        holder = spawn_holder(command, fds[1]);
    } catch (...) {
        ::close(fds[0]);
        ::close(fds[1]);
        throw;
    }
    ::close(fds[1]);
    lucent::info("prefix", "{}: holder running as pid {}", command.prefix.string(), holder);
    std::string output;
    const auto deadline = std::chrono::steady_clock::now() + kStartTimeout;
    bool exited = false;
    int status = 0;
    while (output.find(kPrefixReadyLine) == std::string::npos) {
        if (exited) {
            ::close(fds[0]);
            throw std::runtime_error("the prefix's holder exited (status " +
                                     std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1) +
                                     ") before the session was up; see " + command.log.string());
        }
        if (std::chrono::steady_clock::now() > deadline) {
            ::close(fds[0]);
            throw std::runtime_error("the prefix's session was not up after 5 minutes; see " +
                                     command.log.string());
        }
        // Checked before the read, so a holder that printed and exited is still read.
        exited = ::waitpid(holder, &status, WNOHANG) == holder;
        pollfd ready{fds[0], POLLIN, 0};
        if (::poll(&ready, 1, exited ? 0 : kPollMilliseconds) > 0) {
            char buffer[256];
            const ssize_t got = ::read(fds[0], buffer, sizeof buffer);
            if (got > 0) {
                output.append(buffer, static_cast<std::size_t>(got));
            }
        }
    }
    ::close(fds[0]);
    lucent::info("prefix", "{}: session up", command.prefix.string());
}

void stop_prefix_session(const WineCommand& command) {
    const std::filesystem::path wineserver = wineserver_of(command);
    const int killed = run_and_wait(wineserver, {"-k"}, command.environment);
    const int waited = run_and_wait(wineserver, {"-w"}, command.environment);
    lucent::info("prefix", "{}: session ended (wineserver -k exited {}, -w {})",
                 command.prefix.string(), killed, waited);
}

} // namespace fumarole::launch
