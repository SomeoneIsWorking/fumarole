// A launch beside the start of its prefix's session: the game never starts before Wine is up, nor
// after it failed.
#include "launch/session_gate.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;
using fumarole::launch::SessionGate;

bool opens(const fs::path& file, std::chrono::milliseconds timeout) {
    try {
        SessionGate(file).wait(timeout);
        return true;
    } catch (const std::runtime_error&) {
        return false;
    }
}

bool expect(const char* what, bool holds) {
    if (!holds) {
        std::fprintf(stderr, "FAILED: %s\n", what);
    }
    return holds;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    using namespace std::chrono_literals;
    const fs::path file = argv[1];
    std::ofstream(file, std::ios::trunc).close();
    bool good = expect("a session not up yet is waited for", !opens(file, 50ms));

    std::future<bool> game = std::async(std::launch::async, [&] {
        return opens(file, 10s);
    });
    good &= expect("the game waits", game.wait_for(100ms) == std::future_status::timeout);
    std::ofstream(file) << "up\n";
    good &= expect("and starts once it is up", game.get());

    std::ofstream(file, std::ios::trunc) << "failed\n";
    good &= expect("a failed session starts no game", !opens(file, 10s));
    fs::remove(file);
    good &= expect("nor one given up", !opens(file, 10s));
    return good ? 0 : 1;
}
