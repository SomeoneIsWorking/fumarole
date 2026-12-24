#pragma once

#include "account/session.h"
#include "kv/key_values.h"

#include <string>
#include <string_view>

namespace fumarole::content {

// Which build of an app to install or launch: Steam's oslist, osarch and language values.
struct Platform {
    std::string os;
    std::string arch = "64";
    std::string language = account::kClientLanguage;
};

// The OS whose builds this system takes first, in Steam's oslist spelling: its own, on Android
// Windows.
std::string host_os();

// Whether Steam's comma-separated `oslist` names `os`.
bool names_os(std::string_view oslist, std::string_view os);

// Whether an app info entry with a `config` block (a depot, a launch option) applies to `platform`:
// its oslist must contain the OS and its osarch equal the arch, when those keys are present. Steam
// China's (`realm`) apply to nobody here.
bool targets(const kv::Node& entry, const Platform& platform);

} // namespace fumarole::content
