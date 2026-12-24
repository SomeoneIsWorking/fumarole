#pragma once

#include <string>

namespace fumarole::launcher {

// Makes HKCU\`key` a registry link to HKCU\`target`. A plain `key` is merged into the target first:
// values and subkeys the target lacks move over, and those it has stay. Does nothing when `key`
// links there already. False, reported, when it cannot or when `key` links elsewhere.
bool link_registry_key(const std::wstring& key, const std::wstring& target);

} // namespace fumarole::launcher
