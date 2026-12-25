#include "content/installer.h"

#include "account/licences.h"
#include "account/product_info.h"
#include "content/cdn.h"
#include "content/content_service.h"
#include "content/manifest_fetch.h"
#include "fs/relative_path.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>

namespace fumarole::content {

namespace {

constexpr unsigned kDownloadWorkers = 16;

// The host's build where the app ships one, else Windows, else the first system it names.
std::string default_os(const kv::Node& info) {
    const std::string systems = account::app_oslist(info);
    for (const std::string& os : {host_os(), std::string("windows")}) {
        if (names_os(systems, os)) {
            return os;
        }
    }
    return systems.substr(0, systems.find(','));
}

InstalledDepot installed_depot(const DepotChoice& depot) {
    return {.depot_id = depot.depot_id, .manifest_id = depot.manifest_id, .size = depot.size};
}

// The beta branch Steam's install follows; empty for the public one.
std::string_view beta_branch(const kv::Node& steam_state) {
    const std::string_view branch = steam_state.text("UserConfig/BetaKey");
    return branch == "public" ? std::string_view() : branch;
}

// The depot build an install holds, as a download asks for it.
DepotChoice depot_choice(const InstallRecord& record, const InstalledDepot& installed,
                         const kv::Node& app_info) {
    DepotChoice depot{.depot_id = installed.depot_id,
                      .key_app_id = record.app_id,
                      .manifest_id = installed.manifest_id,
                      .size = installed.size};
    if (const auto source = kv::number_of<std::uint32_t>(
            app_info.text("depots/" + std::to_string(installed.depot_id) + "/depotfromapp"));
        source != 0) {
        depot.key_app_id = source;
    }
    return depot;
}

} // namespace

Installer::Installer(account::Session& session, const Installs& installs,
                     std::filesystem::path apps_root)
    : session_(session), installs_(installs), store_(installs.store()),
      apps_root_(std::move(apps_root)) {
}

std::optional<InstallRecord> Installer::installed(const InstallRequest& request,
                                                  const kv::Node& app_info) const {
    std::optional<InstallRecord> record = installs_.load(request.app_id, request.platform.os);
    if (!record && !request.for_fumarole) {
        record = installs_.steams(request.app_id, request.platform.os, app_info);
    }
    if (!record && request.only_installed) {
        throw std::runtime_error("app " + std::to_string(request.app_id) + " has no " +
                                 (request.platform.os.empty() ? "" : request.platform.os + " ") +
                                 "build installed");
    }
    return record;
}

std::filesystem::path Installer::folder_for(const InstallRequest& request,
                                            const InstallRecord& record,
                                            const std::optional<InstallRecord>& previous,
                                            const kv::Node& app_info) const {
    if (request.path) {
        std::filesystem::path path = std::filesystem::absolute(*request.path);
        if (previous && previous->in_steam() && !same_folder(previous->path, path)) {
            throw std::runtime_error("app " + std::to_string(request.app_id) +
                                     " is already installed in Steam's library at " +
                                     previous->path.string());
        }
        return path;
    }
    if (previous) {
        if (request.library && installs_.libraries().holding(previous->path) !=
                                   installs_.libraries().resolve(*request.library)) {
            lucent::info("install", "app {} stays at {}; `fumarole move` takes it elsewhere",
                         request.app_id, previous->path.string());
        }
        return previous->path;
    }
    if (request.into && !request.library) {
        // Another system's build beside it gets a folder of its own, as in a Steam library.
        const std::string name = default_path(app_info, record.platform.os).filename().string();
        return std::filesystem::absolute(*request.into) /
               (installs_.builds(record.app_id).empty() ? name
                                                        : name + " (" + record.platform.os + ")");
    }
    const std::optional<std::filesystem::path> shared =
        request.for_fumarole ? std::nullopt : installs_.libraries().place(record, request.library);
    return shared ? *shared : default_path(app_info, record.platform.os);
}

void Installer::check_folder(const InstallRecord& record) const {
    installs_.libraries().check_idle(record.app_id, record.path);
    installs_.libraries().check_folder(record);
    for (const InstallRecord& other : installs_.builds(record.app_id)) {
        if (other.platform.os != record.platform.os && same_folder(other.path, record.path)) {
            throw std::runtime_error(record.path.string() + " holds the " + other.platform.os +
                                     " build");
        }
    }
    if (const std::string_view branch = beta_branch(record.steam_state); !branch.empty()) {
        throw std::runtime_error("Steam has app " + std::to_string(record.app_id) +
                                 " on its beta branch " + std::string(branch) +
                                 "; fumarole installs the public one only");
    }
}

InstallReport Installer::install(const InstallRequest& requested) {
    const auto lock = store_.lock(requested.app_id);
    const SteamLibraries& libraries = installs_.libraries();
    InstallRequest request = requested;
    account::Licences licences(session_);
    if (!licences.obtain(request.app_id)) {
        throw std::runtime_error("app " + std::to_string(request.app_id) +
                                 " is not owned by this account and is not free");
    }
    account::ProductInfo product_info(session_.client());
    const kv::Node info = product_info.app(request.app_id);
    const std::optional<InstallRecord> previous = installed(request, info);
    if (previous) {
        request.platform = previous->platform;
    } else if (request.platform.os.empty()) {
        request.platform.os = default_os(info);
    }

    std::vector<DepotChoice> depots = select_depots(info, request.platform, licences);
    if (depots.empty()) {
        throw std::runtime_error("app " + std::to_string(request.app_id) + " has no depot for " +
                                 request.platform.os + "/" + request.platform.arch + "/" +
                                 request.platform.language);
    }

    // Steam's view of the install and a move under way outlive the build.
    InstallRecord record = previous.value_or(InstallRecord{});
    record.app_id = request.app_id;
    record.name = info.text("common/name");
    record.platform = request.platform;
    record.build_id = info.text("depots/branches/public/buildid");
    record.depots.clear();
    for (const DepotChoice& depot : depots) {
        record.depots.push_back(installed_depot(depot));
    }
    installs_.describe(record, info, session_);
    record.path = folder_for(request, record, previous, info);
    if (!record.in_steam()) {
        record.steam_state = libraries.state_at(record.app_id, record.path);
    }
    check_folder(record);
    record.complete = false;
    std::filesystem::create_directories(record.path);
    store_.save(record);
    libraries.withdraw(record.app_id, record.path);
    lucent::info("install", "app {}: {} depots for {}/{} into {}{}", request.app_id, depots.size(),
                 request.platform.os, request.platform.arch, record.path.string(),
                 previous && !previous->complete ? " (resuming)" : "");

    InstallReport report;
    auto start = std::chrono::steady_clock::now();
    NearbySource nearby(request.nearby);
    report.totals = fetch(depots, record.path, request, request.app_id, &nearby);
    install_shared(info, request, licences);
    report.seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    report.steam = libraries.publish(record, installs_.install_scripts(record));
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
        if (store_.has_manifest(installed.depot_id, installed.manifest_id)) {
            continue;
        }
        if (!service || !servers) {
            service.emplace(session_.client());
            servers.emplace(service->servers(session_.cell_id()), record.app_id);
        }
        const DepotChoice depot = depot_choice(record, installed, app_info);
        DepotKey key = service->depot_key(depot.key_app_id, depot.depot_id);
        store_.save_manifest(fetch_manifest(*service, *servers, depot, key));
    }
}

std::vector<DepotFile> Installer::fetch_files(const InstallRecord& record, const kv::Node& app_info,
                                              const std::vector<std::string>& names,
                                              const std::filesystem::path& dir) const {
    store_manifests(record, app_info);
    ContentService service(session_.client());
    ServerPool servers(service.servers(session_.cell_id()), record.app_id);
    std::vector<DepotFile> fetched;
    for (const InstalledDepot& installed : record.depots) {
        const std::optional<Manifest> manifest =
            store_.load_manifest(installed.depot_id, installed.manifest_id);
        if (!manifest) {
            continue;
        }
        std::vector<std::string> held;
        for (const FileMapping& file : manifest->files()) {
            const std::string name = fs::relative_path(file.filename()).generic_string();
            const auto wanted = std::ranges::find_if(names, [&name](const std::string& other) {
                return lucent::text::ascii_iequals(name, other);
            });
            if (wanted == names.end()) {
                continue;
            }
            held.push_back(file.filename());
            // Of a file in several depots the later one stays, as in an install.
            std::erase_if(fetched, [&](const DepotFile& other) {
                return other.name == *wanted;
            });
            fetched.push_back({*wanted, installed.depot_id, installed.manifest_id});
            std::filesystem::create_directories((dir / name).parent_path());
            std::error_code no_copy;
            std::filesystem::copy_file(record.path / name, dir / name,
                                       std::filesystem::copy_options::overwrite_existing, no_copy);
        }
        if (!held.empty()) {
            const DepotChoice depot = depot_choice(record, installed, app_info);
            const DepotKey key = service.depot_key(depot.key_app_id, depot.depot_id);
            DepotDownload(manifest->only(held), key, dir, servers).run(kDownloadWorkers);
        }
    }
    if (fetched.size() != names.size()) {
        throw std::runtime_error("app " + std::to_string(record.app_id) + ": the depots hold " +
                                 std::to_string(fetched.size()) + " of the " +
                                 std::to_string(names.size()) + " files asked for");
    }
    return fetched;
}

DownloadStats Installer::fetch(const std::vector<DepotChoice>& depots,
                               const std::filesystem::path& dir, const InstallRequest& request,
                               std::uint32_t progress_app_id, NearbySource* nearby) const {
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
        DownloadStats stats = DepotDownload(manifest, key, dir, servers, nearby)
                                  .run(kDownloadWorkers, depot_progress);
        depots_done += manifest.original_size();
        totals.files += stats.files;
        totals.chunks_fetched += stats.chunks_fetched;
        totals.chunks_present += stats.chunks_present;
        totals.bytes_fetched += stats.bytes_fetched;
        totals.bytes_nearby += stats.bytes_nearby;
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
            record.depots.push_back(installed_depot(depot));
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
