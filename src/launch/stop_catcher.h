#pragma once

#include <array>
#include <csignal>

namespace fumarole::launch {

// The signals a launcher (openSU, a terminal) stops a game with.
inline constexpr std::array kStopSignals = {SIGTERM, SIGINT, SIGHUP};

// Catches the stop signals while a game runs, without SA_RESTART so waitpid returns, and puts the
// caller's handlers back when it goes. `signal()` is the stop signal that arrived, or 0.
class StopCatcher {
  public:
    StopCatcher();
    ~StopCatcher();
    StopCatcher(const StopCatcher&) = delete;
    StopCatcher& operator=(const StopCatcher&) = delete;

    static int signal();

  private:
    std::array<struct sigaction, kStopSignals.size()> previous_{};
};

// In a forked child before exec: the default handlers and an open signal mask, whatever the
// parent set.
void reset_signals_for_exec();

} // namespace fumarole::launch
