#include "content/installer.h"

#include "account/licences.h"
#include "account/product_info.h"
#include "content/cdn.h"
#include "content/content_service.h"
#include "fs/relative_path.h"

#include <lucent/zip.h>

#include <lucent/log.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <optional>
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

// The host's build where the app ships one, else Windows, else the first system it names.
std::string default_os(const kv::Node& info) {
    const std::string systems = account::app_oslist(info);
    const auto names = [&systems](std::string_view os) {
        for (std::size_t start = 0; start <= systems.size();) {
            const std::size_t end = std::min(systems.find(',', start), systems.size());
            if (std::string_view(systems).substr(start, end - start) == os) {
                return true;
            }
            start = end + 1;
        }
        return false;
    };
    for (const std::string& os : {host_os(), std::string("windows")}) {
        if (names(os)) {
            return os;
        }
    }
    return systems.substr(0, systems.find(','));
}

} // namespace

Installer::Installer(account::Session& session, const InstallStore& store,
                     std::filesystem::path apps_root)
    : session_(session), store_(store), apps_root_(std::move(apps_root)) {
}

InstallReport Installer::install(const InstallRequest& requested) {
    const std::optional<InstallRecord> previous =
        store_.load(requested.app_id, requested.platform.os);
    InstallRequest request = requested;
    account::Licences licences(session_);
    if (!licences.obtain(request.app_id)) {
        throw std::runtime_error("app " + std::to_string(request.app_id) +
                                 " is not owned by this account and is not free");
    }
    account::ProductInfo product_info(session_.client());
    const kv::Node info = product_info.app(request.app_id);
    if (request.platform.os.empty()) {
        request.platform.os = previous ? previous->platform.os : default_os(info);
    }

    std::vector<DepotChoice> depots = select_depots(info, request.platform, licences);
    if (depots.empty()) {
        throw std::runtime_error("app " + std::to_string(request.app_id) + " has no depot for " +
                                 request.platform.os + "/" + request.platform.arch + "/" +
                                 request.platform.language);
    }

    InstallRecord record;
    record.app_id = request.app_id;
    record.name = info.text("common/name");
    record.platform = request.platform;
    record.build_id = info.text("depots/branches/public/buildid");
    if (request.path) {
        record.path = std::filesystem::absolute(*request.path);
    } else if (previous) {
        record.path = previous->path;
    } else {
        record.path = default_path(info, request.platform.os);
    }
    for (const DepotChoice& depot : depots) {
        record.depots.push_back({depot.depot_id, depot.manifest_id, depot.size});
    }
    record.complete = false;
    std::filesystem::create_directories(record.path);
    store_.save(record);
    lucent::info("install", "app {}: {} depots for {}/{} into {}{}", request.app_id, depots.size(),
                 request.platform.os, request.platform.arch, record.path.string(),
                 previous && !previous->complete ? " (resuming)" : "");

    InstallReport report;
    auto start = std::chrono::steady_clock::now();
    report.totals = fetch(depots, record.path, request, request.app_id);
    install_shared(info, request, licences);
    report.seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    record.complete = true;
    store_.save(record);
    report.record = std::move(record);
    return report;
}

std::filesystem::path Installer::default_path(const kv::Node& app_info,
                                              const std::string& os) const {
    std::string_view folder = app_info.text("config/installdir");
    return apps_root_ / os / std::string(folder.empty() ? app_info.text("common/name") : folder);
}

void Installer::store_manifests(const InstallRecord& record, const kv::Node& app_info) const {
    std::optional<ContentService> service;
    std::optional<ServerPool> servers;
    for (const InstalledDepot& installed : record.depots) {
        if (store_.load_manifest(installed.depot_id, installed.manifest_id)) {
            continue;
        }
        if (!service) {
            service.emplace(session_.client());
            servers.emplace(service->servers(session_.cell_id()), record.app_id);
        }
        DepotChoice depot{.depot_id = installed.depot_id,
                          .key_app_id = record.app_id,
                          .manifest_id = installed.manifest_id,
                          .size = installed.size};
        const std::string_view from =
            app_info.text("depots/" + std::to_string(installed.depot_id) + "/depotfromapp");
        if (std::uint32_t source = 0;
            !from.empty() &&
            std::from_chars(from.data(), from.data() + from.size(), source).ec == std::errc{}) {
            depot.key_app_id = source;
        }
        DepotKey key = service->depot_key(depot.key_app_id, depot.depot_id);
        store_.save_manifest(fetch_manifest(*service, *servers, depot, key));
    }
}

DownloadStats Installer::fetch(const std::vector<DepotChoice>& depots,
                               const std::filesystem::path& dir, const InstallRequest& request,
                               std::uint32_t progress_app_id) const {
    ContentService service(session_.client());
    ServerPool servers(service.servers(session_.cell_id()), progress_app_id);
    std::uint64_t app_total = 0;
    for (const DepotChoice& depot : depots) {
        app_total += depot.size;
    }
    DownloadStats totals;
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
                request.progress({.app_id = progress_app_id,
                                  .bytes_done = depots_done + done,
                                  .bytes_total = app_total,
                                  .bytes_per_second = rate});
            };
        }
        DownloadStats stats =
            DepotDownload(manifest, key, dir, servers).run(kDownloadWorkers, depot_progress);
        depots_done += manifest.original_size();
        totals.files += stats.files;
        totals.chunks_fetched += stats.chunks_fetched;
        totals.chunks_present += stats.chunks_present;
        totals.bytes_fetched += stats.bytes_fetched;
        totals.bytes_written += stats.bytes_written;
    }
    return totals;
}

void Installer::install_shared(const kv::Node& app_info, const InstallRequest& request,
                               const account::Licences& licences) const {
    std::vector<SharedDepot> shared = shared_depots(app_info, request.platform);
    account::ProductInfo product_info(session_.client());
    for (size_t i = 0; i < shared.size(); ++i) {
        const std::uint32_t source = shared[i].app_id;
        if (std::ranges::any_of(shared.begin(), shared.begin() + static_cast<std::ptrdiff_t>(i),
                                [&](const SharedDepot& seen) {
                                    return seen.app_id == source;
                                })) {
            continue;
        }
        const kv::Node source_info = product_info.app(source);
        std::vector<DepotChoice> wanted;
        for (const DepotChoice& depot : select_depots(source_info, request.platform, licences)) {
            if (std::ranges::any_of(shared, [&](const SharedDepot& entry) {
                    return entry.app_id == source && entry.depot_id == depot.depot_id;
                })) {
                wanted.push_back(depot);
            }
        }
        std::optional<InstallRecord> previous = store_.load(source, request.platform.os);
        InstallRecord record = previous.value_or(InstallRecord{});
        record.app_id = source;
        record.name = source_info.text("common/name");
        record.platform = request.platform;
        record.build_id = source_info.text("depots/branches/public/buildid");
        if (!previous) {
            record.path = default_path(source_info, request.platform.os);
        }
        for (const DepotChoice& depot : wanted) {
            std::erase_if(record.depots, [&](const InstalledDepot& installed) {
                return installed.depot_id == depot.depot_id;
            });
            record.depots.push_back({depot.depot_id, depot.manifest_id, depot.size});
        }
        record.complete = false;
        std::filesystem::create_directories(record.path);
        store_.save(record);
        lucent::info("install", "app {}: {} shared depots of app {} into {}", request.app_id,
                     wanted.size(), source, record.path.string());
        fetch(wanted, record.path, request, source);
        record.complete = true;
        store_.save(record);
    }
}

} // namespace fumarole::content
