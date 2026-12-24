#pragma once

namespace fumarole::platform {

// Sends the program's log lines to stderr, where the program that runs fumarole reads them
// (diagnostics_default.cpp, diagnostics_android.cpp). FUMAROLE_LOG_FILE still names a file instead.
void log_to_stderr();

} // namespace fumarole::platform
