#include "launch/session_gate.h"

#include <lucent/log.h>

#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace fumarole::launch {

namespace {

constexpr auto kPoll = std::chrono::milliseconds(10);

} // namespace

void SessionGate::wait(std::chrono::milliseconds timeout) const {
    if (!is_set()) {
        return;
    }
    const auto began = std::chrono::steady_clock::now();
    for (;;) {
        std::ifstream file(file_);
        if (!file) {
            throw std::runtime_error("the prefix's session was given up");
        }
        std::string line;
        // A line without its end is still being written.
        if (std::getline(file, line) && !file.eof()) {
            if (line != "up") {
                throw std::runtime_error("the prefix's session did not start");
            }
            break;
        }
        if (std::chrono::steady_clock::now() - began > timeout) {
            throw std::runtime_error("the prefix's session was not up in time");
        }
        std::this_thread::sleep_for(kPoll);
    }
    lucent::info("launch", "waited {} ms for the prefix's session",
                 std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - began)
                     .count());
}

} // namespace fumarole::launch
