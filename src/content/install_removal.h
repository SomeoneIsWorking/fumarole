#pragma once

#include "content/installs.h"

namespace fumarole::content {

// `fumarole uninstall`: removes the files the build's manifests list and the directories they leave
// empty, then its folder when nothing else is in it, Steam's manifest of it and its record; files a
// game wrote there stay. The rest of a stopped move goes too. Throws, with nothing removed, while
// Steam has the install in memory or when a finished build's manifest is not saved.
void uninstall(const Installs& installs, InstallRecord record);

} // namespace fumarole::content
