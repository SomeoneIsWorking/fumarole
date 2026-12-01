#include "content/install_removal.h"

#include "content/manifest.h"
#include "fs/relative_path.h"

#include <lucent/log.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::content {

void remove_build(const InstallStore& store, const InstallRecord& record) {
    std::vector<std::filesystem::path> directories;
    std::size_t removed = 0;
    for (const InstalledDepot& depot : record.depots) {
        std::optional<Manifest> manifest = store.load_manifest(depot.depot_id, depot.manifest_id);
        if (!manifest) {
            lucent::warn("install", "app {}: no manifest {} for depot {}; its {} files stay",
                         record.app_id, depot.manifest_id, depot.depot_id, record.platform.os);
            continue;
        }
        for (const FileMapping& file : manifest->files()) {
            std::filesystem::path path = record.path / fs::relative_path(file.filename());
            if ((file.flags() & kFileFlagDirectory) != 0) {
                directories.push_back(path);
                continue;
            }
            std::error_code error;
            if (std::filesystem::remove(path, error)) {
                ++removed;
            }
        }
    }
    // Deepest first; a directory something else still sits in stays.
    std::ranges::sort(directories, [](const auto& a, const auto& b) {
        return a.native().size() > b.native().size();
    });
    for (const std::filesystem::path& directory : directories) {
        std::error_code error;
        if (std::filesystem::is_empty(directory, error)) {
            std::filesystem::remove(directory, error);
        }
    }
    lucent::info("install", "app {}: removed the {} build's {} files from {}", record.app_id,
                 record.platform.os, removed, record.path.string());
}

void uninstall(const InstallStore& store, std::uint32_t app_id) {
    std::optional<InstallRecord> record = store.load(app_id);
    if (!record) {
        throw std::runtime_error("app " + std::to_string(app_id) + " is not installed by fumarole");
    }
    if (std::filesystem::exists(record->path)) {
        remove_build(store, *record);
        std::error_code error;
        if (std::filesystem::is_empty(record->path, error)) {
            std::filesystem::remove(record->path, error);
        } else {
            lucent::info("uninstall", "app {}: {} keeps files the build did not install", app_id,
                         record->path.string());
        }
    }
    store.forget(app_id);
    lucent::info("uninstall", "app {}: uninstalled", app_id);
}

} // namespace fumarole::content
