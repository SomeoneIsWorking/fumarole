#include "launch/fna_overlay.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "launch/child_process.h"
#include "launch/pe_image.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace fumarole::launch {

namespace {

constexpr std::string_view kXnaAssembly = "Microsoft.Xna.Framework";
constexpr const char* kStampName = ".fumarole-overlay";

bool is_assembly_file(const std::filesystem::path& path) {
    const std::string extension = path.extension().string();
    return lucent::text::ascii_iequals(extension, ".exe") ||
           lucent::text::ascii_iequals(extension, ".dll");
}

// The install's top-level .exe and .dll files, which fna-relink is given.
std::vector<std::string> top_level_assemblies(const std::filesystem::path& install) {
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(install)) {
        if (entry.is_regular_file() && is_assembly_file(entry.path())) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::ranges::sort(names);
    return names;
}

// An assembly reference is stored by name, NUL-terminated, in the metadata string heap.
bool references_xna(const std::filesystem::path& install, const std::vector<std::string>& names) {
    const std::string needle = std::string(kXnaAssembly) + '\0';
    return std::ranges::any_of(names, [&](const std::string& name) {
        return launch::is_dotnet_program(install / name) &&
               fs::read_file(install / name).find(needle) != std::string::npos;
    });
}

// Every directory of the install as a directory, every other entry as a symlink to it.
void mirror(const std::filesystem::path& install, const std::filesystem::path& root) {
    std::filesystem::create_directories(root);
    for (auto it = std::filesystem::recursive_directory_iterator(install);
         it != std::filesystem::recursive_directory_iterator(); ++it) {
        const std::filesystem::path target = root / it->path().lexically_relative(install);
        if (it->is_directory() && !it->is_symlink()) {
            std::filesystem::create_directory(target);
        } else {
            std::filesystem::create_symlink(it->path(), target);
            it.disable_recursion_pending();
        }
    }
}

void replace(const std::filesystem::path& file, const std::filesystem::path& with) {
    std::filesystem::remove(with);
    std::filesystem::rename(file, with);
}

void build(const content::InstallRecord& record, const WineCommand& command,
           const std::filesystem::path& fna, const std::filesystem::path& root,
           const std::vector<std::string>& assemblies) {
    std::filesystem::remove_all(root);
    mirror(record.path, root);
    const std::filesystem::path relinked = root / ".fna-relink";
    std::filesystem::create_directory(relinked);
    // A .NET Framework program run in the game's prefix; Wine opens a directory given as a unix
    // path in Explorer, so every directory goes as a Z: path.
    std::vector<std::string> arguments{wine_drive_path(fna / "relink" / "fna-relink.exe"),
                                       wine_drive_path(fna), wine_drive_path(record.path),
                                       wine_drive_path(relinked)};
    arguments.insert(arguments.end(), assemblies.begin(), assemblies.end());
    const int status = run_and_wait(command.wine, arguments, command.environment);
    if (status != 0) {
        throw std::runtime_error("fna-relink refused app " + std::to_string(record.app_id) +
                                 " (exit " + std::to_string(status) + ")");
    }
    for (const auto& entry : std::filesystem::directory_iterator(relinked)) {
        replace(entry.path(), root / entry.path().filename());
    }
    std::filesystem::remove(relinked);
    for (const auto& entry : std::filesystem::directory_iterator(fna)) {
        if (entry.is_regular_file() && is_assembly_file(entry.path())) {
            std::filesystem::remove(root / entry.path().filename());
            std::filesystem::copy_file(entry.path(), root / entry.path().filename());
        }
    }
}

} // namespace

FnaOverlays::FnaOverlays(std::filesystem::path data_dir) : data_dir_(std::move(data_dir)) {
}

std::optional<FnaRoute> FnaOverlays::route(const content::InstallRecord& record,
                                           const WineCommand& command) const {
    const std::filesystem::path fna = command.wine.parent_path().parent_path() / "fna";
    if (!std::filesystem::is_regular_file(fna / "FNA.dll") ||
        !launch::is_dotnet_program(command.executable)) {
        return std::nullopt;
    }
    const std::filesystem::path root =
        data_dir_ / "overlays" / std::to_string(record.app_id) / record.platform.os;
    const std::string stamp = record.build_id + "\n" + fs::read_file(fna / "SOURCE");
    std::error_code error;
    if (!std::filesystem::exists(root / kStampName, error) ||
        fs::read_file(root / kStampName) != stamp) {
        const std::vector<std::string> assemblies = top_level_assemblies(record.path);
        if (!references_xna(record.path, assemblies)) {
            return std::nullopt;
        }
        lucent::info("launch", "app {}: building its FNA overlay in {}", record.app_id,
                     root.string());
        build(record, command, fna, root, assemblies);
        fs::write_file_atomically(root / kStampName, stamp, fs::kSharedFile);
    }
    return FnaRoute{.root = root,
                    .environment = {{"FNA3D_FORCE_DRIVER", "D3D11"},
                                    {"SDL_VIDEO_MINIMIZE_ON_FOCUS_LOSS", "0"}}};
}

} // namespace fumarole::launch
