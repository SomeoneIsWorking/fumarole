#pragma once

#include <sys/types.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::launch {

// Starts `command` (a program path, then its arguments) as a child in its own process group, with
// `environment` set over fumarole's own. Throws when it cannot be started.
pid_t start_in_own_group(const std::vector<std::string>& command,
                         const std::vector<std::pair<std::string, std::string>>& environment);

// Starts `command` as a child in `working_dir` with `environment` set over fumarole's own.
pid_t start_child(const std::vector<std::string>& command,
                  const std::vector<std::pair<std::string, std::string>>& environment,
                  const std::string& working_dir);

// Waits for `child` and returns its exit status (128 + signal if killed). A stop signal meanwhile
// (StopCatcher, which the caller holds) is passed to `target`, a pid or a negative process group;
// after a grace period `target` is killed.
int wait_passing_stops(pid_t child, pid_t target, std::string_view what);

} // namespace fumarole::launch
