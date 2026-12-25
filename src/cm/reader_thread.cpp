#include "cm/reader_thread.h"

#ifndef _WIN32
#include <csignal>
#endif

#include <utility>

namespace fumarole::cm {

std::thread start_reader_thread(std::function<void()> body) {
#ifdef _WIN32
    return std::thread(std::move(body));
#else
    // Set around the start, as a thread takes its mask from the one that makes it. A fault's signal
    // stays open: it belongs to the thread that caused it.
    sigset_t blocked;
    sigset_t previous;
    sigfillset(&blocked);
    for (const int fault : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGTRAP, SIGABRT}) {
        sigdelset(&blocked, fault);
    }
    ::pthread_sigmask(SIG_SETMASK, &blocked, &previous);
    try {
        std::thread thread(std::move(body));
        ::pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        return thread;
    } catch (...) {
        ::pthread_sigmask(SIG_SETMASK, &previous, nullptr);
        throw;
    }
#endif
}

} // namespace fumarole::cm
