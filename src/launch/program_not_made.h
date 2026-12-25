#pragma once

#include <stdexcept>

namespace fumarole::launch {

// Steam did not make a game's program, so the game cannot start.
class ProgramNotMade : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

} // namespace fumarole::launch
