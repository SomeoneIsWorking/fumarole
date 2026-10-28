#pragma once

#include "account/session.h"
#include "kv/key_values.h"

#include <string>

namespace fumarole::content {

// Which build of an app to install or launch: Steam's oslist, osarch and language values.
struct Platform {
    std::string os;
    std::string arch = "64";
    std::string language = account::kClientLanguage;
};

// The host OS in Steam's oslist spelling.
std::string host_os();

// Whether an app info entry with a `config` block (a depot, a launch option) applies to `platform`:
// its oslist must contain the OS and its osarch equal the arch, when those keys are present.
bool targets(const kv::Node& entry, const Platform& platform);

} // namespace fumarole::content
