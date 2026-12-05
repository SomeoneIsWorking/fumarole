#pragma once

#include "content/install_store.h"

#include <cstdint>
#include <string_view>

namespace fumarole::content {

// `fumarole uninstall`: removes the files the build's manifests list and the directories they leave
// empty, then its folder when nothing else is in it, then its record; files a game wrote there
// stay. An empty OS removes every build. Throws when fumarole installed no such build.
void uninstall(const InstallStore& store, std::uint32_t app_id, std::string_view os);

} // namespace fumarole::content
