#include "launcher/steam_folder.h"

#include "launch/launcher_contract.h"
#include "launcher/registry_string.h"
#include "launcher/report.h"

#include <windows.h>

namespace fumarole::launcher {

void name_steam_folder() {
    const DWORD attributes = GetFileAttributesW(launch::kSteamFolderW);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return;
    }
    if (write_registry_string(HKEY_LOCAL_MACHINE, launch::kSteamKeyW, launch::kInstallPathW,
                              launch::kSteamFolderW) != ERROR_SUCCESS) {
        note(L"the registry does not name Steam's folder; a program Steam made may end by itself");
    }
}

} // namespace fumarole::launcher
