#pragma once

#include <string>

namespace fumarole::launcher {

// One line on stderr, which the caller's log keeps: `what` and the last Windows error.
void report(const std::wstring& what);
// One line on stderr: what the launcher is doing.
void note(const std::wstring& what);

} // namespace fumarole::launcher
