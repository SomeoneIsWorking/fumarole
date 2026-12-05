#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// Runs `program arguments` with `environment` set over fumarole's own and waits for it; returns its
// exit status, or -1 when it did not exit normally. Throws when it cannot be started.
int run_and_wait(const std::filesystem::path& program, std::vector<std::string> arguments,
                 const std::vector<std::pair<std::string, std::string>>& environment);

} // namespace fumarole::launch
