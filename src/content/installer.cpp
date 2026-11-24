#include "content/installer.h"

#include "account/licences.h"
#include "account/product_info.h"
#include "content/cdn.h"
#include "content/content_service.h"
#include "fs/relative_path.h"

#include <lucent/zip.h>

#include <lucent/log.h>

#include <algorithm>
#include <chrono>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr unsigned kDownloadWorkers = 16;

Manifest fetch_manifest(ContentService& service, ServerPool& servers, const DepotChoice& depot,
                        const DepotKey& key) {
    std::uint64_t code = service.manifest_request_code(depot);
    CdnClient cdn(servers);
    std::string zipped = cdn.manifest(depot.depot_id, depot.manifest_id, code);
    std::vector<std::uint8_t> bytes;
    std::string error;
    if (!lucent::zip::read_single_entry(
            std::span(reinterpret_cast<const std::uint8_t*>(zipped.data()), zipped.size()), bytes,
            error)) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": manifest archive: " + error);
    }
    Manifest manifest = Manifest::parse(bytes);
    if (manifest.depot_id() != depot.depot_id || manifest.manifest_id() != depot.manifest_id) {
        throw std::runtime_error("depot " + std::to_string(depot.depot_id) +
                                 ": the content server sent a different manifest");
    }
    manifest.decrypt_names(key);
    return manifest;
}

// Installing the other OS's build replaces the install, as Steam does when its platform setting
// changes: the files the previous build's manifests list go first, then its directories left
// empty. Anything else in the folder (saves a game wrote there) stays.
void remove_previous_build(const InstallStore& store, const InstallRecord& previous) {
    std::vector<std::filesystem::path> directories;
    std::size_t removed = 0;
    for (const InstalledDepot& depot : previous.depots) {
        std::optional<Manifest> manifest = store.load_manifest(depot.depot_id, depot.manifest_id);
        if (!manifest) {
            lucent::warn("install", "app {}: no manifest {} for depot {}; its {} files stay",
                         previous.app_id, depot.manifest_id, depot.depot_id, previous.platform.os);
            continue;
        }
        for (const FileMapping& file : manifest->files()) {
            std::filesystem::path path = previous.path / fs::relative_path(file.filename());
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
    lucent::info("install", "app {}: removed the {} build's {} files from {}", previous.app_id,
                 previous.platform.os, removed, previous.path.string());
}

} // namespace

Installer::Installer(account::Session& session, const InstallStore& store,
                     std::filesystem::path apps_root)
    : session_(session), store_(store), apps_root_(std::move(apps_root)) {
}

InstallReport Installer::install(const InstallRequest& request) {
    account::Licences licences(session_);
    if (!licences.owns(request.app_id)) {
        throw std::runtime_error("app " + std::to_string(request.app_id) +
                                 " is not owned by this account");
    }
    account::ProductInfo product_info(session_.client());
    const kv::Node info = product_info.app(request.app_id);

    std::vector<DepotChoice> depots = select_depots(info, request.platform, licences);
    if (depots.empty()) {
        throw std::runtime_error("app " + std::to_string(request.app_id) + " has no depot for " +
                                 request.platform.os + "/" + request.platform.arch + "/" +
                                 request.platform.language);
    }

    InstallRecord record;
    std::optional<InstallRecord> previous = store_.load(request.app_id);
    record.app_id = request.app_id;
    record.name = info.text("common/name");
    record.platform = request.platform;
    record.build_id = info.text("depots/branches/public/buildid");
    if (request.path) {
        record.path = std::filesystem::absolute(*request.path);
    } else if (previous) {
        record.path = previous->path;
    } else {
        std::string_view folder = info.text("config/installdir");
        record.path = apps_root_ / std::string(folder.empty() ? record.name : folder);
    }
    for (const DepotChoice& depot : depots) {
        record.depots.push_back({depot.depot_id, depot.manifest_id, depot.size});
    }
    if (previous && previous->platform.os != request.platform.os &&
        std::filesystem::exists(previous->path)) {
        remove_previous_build(store_, *previous);
    }
    record.complete = false;
    std::filesystem::create_directories(record.path);
    store_.save(record);
    lucent::info("install", "app {}: {} depots for {}/{} into {}{}", request.app_id, depots.size(),
                 request.platform.os, request.platform.arch, record.path.string(),
                 previous && !previous->complete ? " (resuming)" : "");

    ContentService service(session_.client());
    ServerPool servers(service.servers(session_.cell_id()), request.app_id);
    InstallReport report;
    auto start = std::chrono::steady_clock::now();
    std::uint64_t app_total = 0;
    for (const DepotChoice& depot : depots) {
        app_total += depot.size;
    }
    std::uint64_t depots_done = 0;
    for (const DepotChoice& depot : depots) {
        DepotKey key = service.depot_key(depot.key_app_id, depot.depot_id);
        Manifest manifest = fetch_manifest(service, servers, depot, key);
        store_.save_manifest(manifest);
        lucent::info("install", "depot {} manifest {}: {} entries, {} bytes", depot.depot_id,
                     depot.manifest_id, manifest.files().size(), manifest.original_size());
        DepotDownload::Progress depot_progress;
        if (request.progress) {
            depot_progress = [&](std::uint64_t done, std::uint64_t, double rate) {
                request.progress({.app_id = request.app_id,
                                  .bytes_done = depots_done + done,
                                  .bytes_total = app_total,
                                  .bytes_per_second = rate});
            };
        }
        DownloadStats stats = DepotDownload(manifest, key, record.path, servers)
                                  .run(kDownloadWorkers, depot_progress);
        depots_done += manifest.original_size();
        report.totals.files += stats.files;
        report.totals.chunks_fetched += stats.chunks_fetched;
        report.totals.chunks_present += stats.chunks_present;
        report.totals.bytes_fetched += stats.bytes_fetched;
        report.totals.bytes_written += stats.bytes_written;
    }
    report.seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    record.complete = true;
    store_.save(record);
    report.record = record;
    return report;
}

} // namespace fumarole::content
