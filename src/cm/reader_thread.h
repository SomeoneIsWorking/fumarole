#pragma once

#include <functional>
#include <thread>

namespace fumarole::cm {

// Starts a thread that takes none of the process's signals: a stop signal has to interrupt the
// thread that waits for the game, and a game's own handlers never run on the steamclient's thread.
std::thread start_reader_thread(std::function<void()> body);

} // namespace fumarole::cm
