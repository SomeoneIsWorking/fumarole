#pragma once

#include "content/install_store.h"

#include <cstdint>

namespace fumarole::content {

// Removes the files `record`'s manifests list, then its directories left empty; anything else in
// the folder (saves a game wrote there) stays. Installing another OS's build does this first.
void remove_build(const InstallStore& store, const InstallRecord& record);

// `fumarole uninstall`: the app's build removed, its folder too when nothing else is left in it,
// then its record. Throws when fumarole did not install the app.
void uninstall(const InstallStore& store, std::uint32_t app_id);

} // namespace fumarole::content
