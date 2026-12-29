#include "launch/steamstub_shell.h"

#include "launch/pe_image.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace fumarole::launch {

namespace {

bool is_program_name(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char letter) {
        return static_cast<char>(std::tolower(letter));
    });
    return extension == ".exe";
}

} // namespace

bool needs_signed_steamclient(const std::filesystem::path& exe_path) {
    if (has_steamstub(exe_path)) {
        return true;
    }
    std::error_code error;
    for (const std::filesystem::directory_entry& beside :
         std::filesystem::directory_iterator(exe_path.parent_path(), error)) {
        if (is_program_name(beside.path()) && has_steamstub(beside.path()) &&
            is_64bit_program(beside.path()) == is_64bit_program(exe_path)) {
            return true;
        }
    }
    return false;
}

std::optional<std::filesystem::path> genuine_steamclient_dir(const content::InstallStore& store) {
    const std::optional<content::InstallRecord> record =
        store.load(kSteamworksRedistAppId, "windows");
    // A download cut short leaves every file at its full size with parts unwritten.
    if (!record || !record->complete) {
        return std::nullopt;
    }
    for (const char* name : {"steamclient64.dll", "tier0_s64.dll", "vstdlib_s64.dll",
                             "steamclient.dll", "tier0_s.dll", "vstdlib_s.dll"}) {
        if (!std::filesystem::is_regular_file(record->path / name)) {
            return std::nullopt;
        }
    }
    return record->path;
}

} // namespace fumarole::launch
