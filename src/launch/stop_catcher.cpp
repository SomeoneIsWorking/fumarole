#include "launch/stop_catcher.h"

namespace fumarole::launch {

namespace {

volatile std::sig_atomic_t stop_signal = 0;

extern "C" void note_stop(int signal) {
    stop_signal = signal;
}

} // namespace

StopCatcher::StopCatcher() {
    stop_signal = 0;
    struct sigaction action{};
    action.sa_handler = note_stop;
    sigemptyset(&action.sa_mask);
    for (std::size_t i = 0; i < kStopSignals.size(); ++i) {
        ::sigaction(kStopSignals[i], &action, &previous_[i]);
    }
}

StopCatcher::~StopCatcher() {
    for (std::size_t i = 0; i < kStopSignals.size(); ++i) {
        ::sigaction(kStopSignals[i], &previous_[i], nullptr);
    }
}

int StopCatcher::signal() {
    return static_cast<int>(stop_signal);
}

void reset_signals_for_exec() {
    sigset_t none;
    sigemptyset(&none);
    ::sigprocmask(SIG_SETMASK, &none, nullptr);
    for (int signal : kStopSignals) {
        ::signal(signal, SIG_DFL);
    }
}

} // namespace fumarole::launch
