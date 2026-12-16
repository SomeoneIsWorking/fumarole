#include "launch/steamstub_shell.h"

#include "launch/pe_image.h"

namespace fumarole::launch {

bool needs_signed_steamclient(const std::filesystem::path& exe_path) {
    return is_64bit_program(exe_path) && has_steamstub(exe_path);
}

std::optional<std::filesystem::path>
genuine_steamclient_dir(const content::InstallStore& store) {
    const std::optional<content::InstallRecord> record =
        store.load(kSteamworksRedistAppId, "windows");
    if (!record) {
        return std::nullopt;
    }
    for (const char* name : {"steamclient64.dll", "tier0_s64.dll", "vstdlib_s64.dll"}) {
        if (!std::filesystem::is_regular_file(record->path / name)) {
            return std::nullopt;
        }
    }
    return record->path;
}

} // namespace fumarole::launch
