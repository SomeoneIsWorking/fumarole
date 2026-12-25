#pragma once

namespace fumarole::launcher {

// Has the registry name Steam's folder in this prefix, where a program Steam made looks for the
// folders it checks (launcher_contract.h). Does nothing in a prefix without that folder.
void name_steam_folder();

} // namespace fumarole::launcher
