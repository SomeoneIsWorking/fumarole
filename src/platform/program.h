#pragma once

#include <string>
#include <vector>

namespace fumarole::platform {

// A program and its arguments laid out for exec before the fork, so the child allocates nothing.
// The one place a program is started from (program_posix.cpp, program_android.cpp).
class Program {
  public:
    // The program's path, then its arguments.
    explicit Program(std::vector<std::string> command);
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // Replaces the calling process with the program; returns, with errno, only when it cannot.
    void exec() const;

  private:
    std::vector<std::string> words_;
    // The path twice, then the arguments: the argv of a loader given the program, and from its
    // second entry on the program's own.
    std::vector<char*> argv_;
};

} // namespace fumarole::platform
