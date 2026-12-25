// A program is started beside a connection's thread as `launch` does: it gets the environment laid
// out for it, and a stop signal reaches the wait for it, not the thread.

#include "cm/reader_thread.h"
#include "launch/child_process.h"
#include "launch/process_group.h"
#include "launch/stop_catcher.h"

#include <sys/types.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "failed: %s\n", what);
        ++failures;
    }
}

} // namespace

int main() {
    using namespace fumarole;
    std::atomic<bool> stop{false};
    std::atomic<int> blocked{0};
    std::thread reader = cm::start_reader_thread([&] {
        sigset_t mask;
        ::pthread_sigmask(SIG_SETMASK, nullptr, &mask);
        for (const int signal : launch::kStopSignals) {
            blocked += ::sigismember(&mask, signal);
        }
        while (!stop) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    });

    ::setenv("FUMAROLE_TEST_KEPT", "kept", 1);
    ::setenv("FUMAROLE_TEST_SET", "old", 1);
    const int status = launch::run_and_wait(
        "/bin/sh",
        {"-c",
         "[ \"$FUMAROLE_TEST_KEPT $FUMAROLE_TEST_SET $FUMAROLE_TEST_NEW\" = 'kept new a=b' ] && "
         "[ \"$(env | grep -c ^FUMAROLE_TEST_SET=)\" = 1 ]"},
        {{"FUMAROLE_TEST_SET", "new"}, {"FUMAROLE_TEST_NEW", "a=b"}});
    check(status == 0, "the child has the environment set over the process's own");

    {
        launch::StopCatcher catcher;
        const pid_t child = launch::start_child({"/bin/sleep", "30"}, {}, "/");
        std::thread stopper([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            ::kill(::getpid(), SIGTERM);
        });
        const auto begin = std::chrono::steady_clock::now();
        const int code = launch::wait_passing_stops(child, child, "sleep");
        stopper.join();
        check(code == 128 + SIGTERM, "the stop is the child's status");
        check(std::chrono::steady_clock::now() - begin < std::chrono::seconds(5),
              "the stop ends the wait");
    }

    stop = true;
    reader.join();
    check(blocked == static_cast<int>(launch::kStopSignals.size()),
          "the reader thread takes no stop signal");
    return failures == 0 ? 0 : 1;
}
