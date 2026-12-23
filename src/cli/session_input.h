#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::cli {

using Words = std::vector<std::string>;

// A command that is not one of the session's, or has the wrong arguments.
class NotACommand : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// The words of a session's line, a JSON array of strings; throws NotACommand.
Words words_of(const std::string& line);

// Writes a line to standard output at once.
void print_line(const std::string& line);

// Standard input's lines, read on a thread of their own so that work under way does not keep them
// waiting.
class InputLines {
  public:
    // The thread may outlive this object: nothing ends a read of standard input early.
    InputLines();

    // The next line that has arrived, without waiting.
    std::optional<std::string> take();
    // Waits for the next line; nullopt at the end of input.
    std::optional<std::string> wait();
    // Waits for a line, the end of input or `other`, which is asked again after each `wake`;
    // false at the end of input.
    bool wait_for(const std::function<bool()>& other);
    void wake();

  private:
    struct Lines;
    std::shared_ptr<Lines> lines_;
};

} // namespace fumarole::cli
