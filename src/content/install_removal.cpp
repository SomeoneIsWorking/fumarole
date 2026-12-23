#include "content/install_removal.h"

#include "content/manifest.h"
#include "fs/folder_copy.h"
#include "fs/relative_path.h"

#include <lucent/log.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::content {

namespace {

// Every depot's manifest; a depot of an unfinished build may have none, and then no files either.
std::vector<Manifest> manifests_of(const InstallStore& store, const InstallRecord& record) {
    std::vector<Manifest> manifests;
    for (const InstalledDepot& depot : record.depots) {
        std::optional<Manifest> manifest = store.load_manifest(depot.depot_id, depot.manifest_id);
        if (manifest) {
            manifests.push_back(std::move(*manifest));
        } else if (record.complete) {
            throw std::runtime_error("manifest " + std::to_string(depot.manifest_id) +
                                     " of depot " + std::to_string(depot.depot_id) +
                                     " is not saved, so its files are not known");
        }
    }
    return manifests;
}

void remove_files(const InstallRecord& record, const std::vector<Manifest>& manifests) {
    std::vector<std::filesystem::path> directories;
    std::size_t removed = 0;
    for (const Manifest& manifest : manifests) {
        for (const FileMapping& file : manifest.files()) {
            const std::filesystem::path relative = fs::relative_path(file.filename());
            for (std::filesystem::path parent = relative.parent_path(); !parent.empty();
                 parent = parent.parent_path()) {
                directories.push_back(record.path / parent);
            }
            if ((file.flags() & kFileFlagDirectory) != 0) {
                directories.push_back(record.path / relative);
                continue;
            }
            std::error_code error;
            if (std::filesystem::remove(record.path / relative, error)) {
                ++removed;
            }
        }
    }
    // Deepest first; a directory something else still sits in stays.
    std::ranges::sort(directories, [](const auto& a, const auto& b) {
        return a.native().size() > b.native().size();
    });
    directories.push_back(record.path);
    for (const std::filesystem::path& directory : directories) {
        std::error_code error;
        if (std::filesystem::is_empty(directory, error) && !error) {
            std::filesystem::remove(directory, error);
        }
    }
    lucent::info("uninstall", "app {}: removed the {} build's {} files from {}{}", record.app_id,
                 record.platform.os, removed, record.path.string(),
                 std::filesystem::exists(record.path) ? ", which keeps files it did not install"
                                                      : "");
}

} // namespace

void uninstall(const Installs& installs, InstallRecord record) {
    const InstallStore& store = installs.store();
    const SteamLibraries& libraries = installs.libraries();
    const auto lock = store.lock(record.app_id);
    if (!libraries.holds_other_build(record)) {
        libraries.check_idle(record.app_id, record.path);
        const std::vector<Manifest> manifests = manifests_of(store, record);
        // Unfinished from here, so an uninstall stopped midway can be run again.
        record.complete = false;
        store.save(record);
        libraries.withdraw(record.app_id, record.path);
        for (const std::filesystem::path& other : {record.moving_to, record.moved_from}) {
            if (!other.empty() && !same_folder(other, record.path)) {
                fs::remove_copied(other, record.path);
            }
        }
        if (std::filesystem::exists(record.path)) {
            remove_files(record, manifests);
        }
    }
    store.forget(record.app_id, record.platform.os);
    lucent::info("uninstall", "app {}: {} build uninstalled", record.app_id, record.platform.os);
}

} // namespace fumarole::content
