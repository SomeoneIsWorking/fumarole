#pragma once

#include <string>
#include <utility>
#include <vector>

namespace fumarole::platform {

// A program, its arguments and its environment laid out for exec before the fork: the child of a
// process with threads may allocate nothing. The one place a program is started from
// (program_posix.cpp, program_android.cpp).
class Program {
  public:
    // The program's path, then its arguments; `environment` is set over the calling process's own.
    explicit Program(std::vector<std::string> command,
                     const std::vector<std::pair<std::string, std::string>>& environment = {});
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // Replaces the calling process with the program; returns, with errno, only when it cannot.
    void exec() const;

  private:
    std::vector<std::string> words_;
    // The path twice, then the arguments: the argv of a loader given the program, and from its
    // second entry on the program's own.
    std::vector<char*> argv_;
    std::vector<std::string> variables_;
    std::vector<char*> envp_;
};

} // namespace fumarole::platform
