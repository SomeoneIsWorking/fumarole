#pragma once

#include <sys/types.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// A child process in its own group whose stdin takes `input` and then stays open until this object
// goes or `close_input` is called, and whose stdout is read here line by line; its stderr goes to
// `log`. `input` passes through the pipe alone. What is left of the group is killed at the end.
class PipedChild {
  public:
    PipedChild(const std::vector<std::string>& command,
               const std::vector<std::pair<std::string, std::string>>& environment,
               const std::string& input, const std::filesystem::path& log);
    ~PipedChild();
    PipedChild(const PipedChild&) = delete;
    PipedChild& operator=(const PipedChild&) = delete;

    enum class Read : std::uint8_t { Line, End, Late };
    // The next line of stdout, waiting for it until `deadline`.
    Read line(std::string& text, std::chrono::steady_clock::time_point deadline);
    void close_input();
    // The exit status once the child ends (128 + signal if killed); none when `deadline` comes
    // first.
    std::optional<int> wait(std::chrono::steady_clock::time_point deadline);

  private:
    pid_t child_ = -1;
    int input_ = -1;
    int output_ = -1;
    std::string buffer_;
    bool waited_ = false;
};

} // namespace fumarole::launch
