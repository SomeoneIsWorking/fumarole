#include "launch/fna_route.h"

#include "fs/read_file.h"
#include "launch/pe_image.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <string_view>

namespace fumarole::launch {

namespace {

constexpr std::string_view kXnaAssembly = "Microsoft.Xna.Framework";

bool is_assembly_file(const std::filesystem::path& path) {
    const std::string extension = path.extension().string();
    return lucent::text::ascii_iequals(extension, ".exe") ||
           lucent::text::ascii_iequals(extension, ".dll");
}

// An assembly reference is stored by name, NUL-terminated, in the metadata string heap.
bool folder_references_xna(const std::filesystem::path& folder) {
    const std::string needle = std::string(kXnaAssembly) + '\0';
    return std::ranges::any_of(std::filesystem::directory_iterator(folder),
                               [&](const std::filesystem::directory_entry& entry) {
                                   return entry.is_regular_file() &&
                                          is_assembly_file(entry.path()) &&
                                          is_dotnet_program(entry.path()) &&
                                          fs::read_file(entry.path()).find(needle) !=
                                              std::string::npos;
                               });
}

} // namespace

std::optional<FnaRoute> fna_route(const WineCommand& command) {
    const std::filesystem::path loader =
        command.wine.parent_path().parent_path() / "fna" / "fna-launch.exe";
    if (!std::filesystem::is_regular_file(loader) || !is_dotnet_program(command.executable) ||
        !folder_references_xna(command.executable.parent_path())) {
        return std::nullopt;
    }
    const std::filesystem::path log =
        command.log.parent_path() / (std::to_string(command.app_id) + "-fna.log");
    lucent::info("launch", "app {}: XNA game, starting it on FNA through {}", command.app_id,
                 loader.string());
    return FnaRoute{.loader = loader,
                    .environment = {{"FNA3D_FORCE_DRIVER", "D3D11"},
                                    {"SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS", "0"},
                                    {"FNA_LAUNCH_LOG", wine_drive_path(log)}}};
}

} // namespace fumarole::launch
