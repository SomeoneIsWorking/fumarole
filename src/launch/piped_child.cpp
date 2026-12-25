#include "launch/piped_child.h"

#include "launch/stop_catcher.h"
#include "platform/program.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace fumarole::launch {

namespace {

constexpr int kExecFailed = 127;
constexpr int kSignalBase = 128;
// Well within what every system's pipe holds before anyone reads it.
constexpr std::size_t kLargestInput = 4096;
constexpr auto kWaitStep = std::chrono::milliseconds(50);

std::array<int, 2> make_pipe() {
    std::array<int, 2> ends{};
    if (::pipe(ends.data()) != 0) {
        throw std::runtime_error(std::string("cannot open a pipe: ") + std::strerror(errno));
    }
    for (const int end : ends) {
        ::fcntl(end, F_SETFD, FD_CLOEXEC);
    }
    return ends;
}

void close_end(int& end) {
    if (end >= 0) {
        ::close(end);
        end = -1;
    }
}

} // namespace

PipedChild::PipedChild(const std::vector<std::string>& command,
                       const std::vector<std::pair<std::string, std::string>>& environment,
                       const std::string& input, const std::filesystem::path& log) {
    // Written before the child starts, so no write can block or find it gone.
    if (input.size() > kLargestInput) {
        throw std::runtime_error("too much input for " + command.front());
    }
    const platform::Program program(command);
    const int errors = ::open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (errors < 0) {
        throw std::runtime_error("cannot write " + log.string() + ": " + std::strerror(errno));
    }
    std::array<int, 2> to_child = make_pipe();
    std::array<int, 2> from_child = make_pipe();
    const bool written =
        ::write(to_child[1], input.data(), input.size()) == static_cast<ssize_t>(input.size());
    child_ = written ? ::fork() : -1;
    if (child_ == 0) {
        ::setpgid(0, 0);
        reset_signals_for_exec();
        for (const auto& [name, value] : environment) {
            ::setenv(name.c_str(), value.c_str(), 1);
        }
        if (::dup2(to_child[0], STDIN_FILENO) >= 0 && ::dup2(from_child[1], STDOUT_FILENO) >= 0 &&
            ::dup2(errors, STDERR_FILENO) >= 0) {
            program.exec();
        }
        ::_exit(kExecFailed);
    }
    ::close(errors);
    ::close(to_child[0]);
    ::close(from_child[1]);
    input_ = to_child[1];
    output_ = from_child[0];
    if (child_ < 0) {
        close_end(input_);
        close_end(output_);
        throw std::runtime_error("cannot start " + command.front());
    }
    ::setpgid(child_, child_);
}

PipedChild::~PipedChild() {
    close_end(input_);
    close_end(output_);
    if (!waited_) {
        ::kill(-child_, SIGKILL);
        while (::waitpid(child_, nullptr, 0) < 0 && errno == EINTR) {
        }
    }
}

void PipedChild::close_input() {
    close_end(input_);
}

PipedChild::Read PipedChild::line(std::string& text,
                                  std::chrono::steady_clock::time_point deadline) {
    while (true) {
        if (const std::size_t end = buffer_.find('\n'); end != std::string::npos) {
            text = buffer_.substr(0, end);
            buffer_.erase(0, end + 1);
            if (text.ends_with('\r')) {
                text.pop_back();
            }
            return Read::Line;
        }
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (left.count() <= 0) {
            return Read::Late;
        }
        pollfd ready{.fd = output_, .events = POLLIN, .revents = 0};
        if (::poll(&ready, 1, static_cast<int>(std::min<long long>(left.count(), INT_MAX))) <= 0) {
            continue;
        }
        std::array<char, 4096> bytes{};
        const ssize_t count = ::read(output_, bytes.data(), bytes.size());
        if (count > 0) {
            buffer_.append(bytes.data(), static_cast<std::size_t>(count));
        } else if (count == 0 || errno != EINTR) {
            return Read::End;
        }
    }
}

std::optional<int> PipedChild::wait(std::chrono::steady_clock::time_point deadline) {
    int status = 0;
    while (true) {
        const pid_t waited = ::waitpid(child_, &status, WNOHANG);
        if (waited == child_) {
            waited_ = true;
            return WIFEXITED(status) ? WEXITSTATUS(status) : kSignalBase + WTERMSIG(status);
        }
        if ((waited < 0 && errno != EINTR) || std::chrono::steady_clock::now() >= deadline) {
            return std::nullopt;
        }
        std::this_thread::sleep_for(kWaitStep);
    }
}

} // namespace fumarole::launch
