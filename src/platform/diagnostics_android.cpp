#include "platform/diagnostics.h"

#include <lucent/config.h>
#include <lucent/log.h>

#include <cstdio>
#include <string_view>

namespace fumarole::platform {

// Lucent's default there is logcat, which the app that runs fumarole does not read.
void log_to_stderr() {
    if (!lucent::config::log_file_path().empty()) {
        return;
    }
    lucent::set_sink([](lucent::Level /*level*/, std::string_view line) {
        std::fwrite(line.data(), 1, line.size(), stderr);
        std::fputc('\n', stderr);
    });
}

} // namespace fumarole::platform
