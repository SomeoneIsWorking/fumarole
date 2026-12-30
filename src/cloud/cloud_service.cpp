#include "cloud/cloud_service.h"

#include "crypto/sha1.h"

#include <steammessages_cloud.steamclient.pb.h>

#include <lucent/log.h>
#include <lucent/zip.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <exception>
#include <future>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace fumarole::cloud {

namespace {

constexpr auto kCallTimeout = std::chrono::seconds(30);
constexpr auto kTransferTimeout = std::chrono::seconds(120);
constexpr std::size_t kDownloadsAtOnce = 8;
constexpr long kHttpOk = 200;
constexpr long kHttpLastSuccess = 299;

// EHTTPMethod, as Steam numbers it in upload block requests.
constexpr std::array<const char*, 8> kHttpMethods = {"",    "GET",    "HEAD",    "POST",
                                                     "PUT", "DELETE", "OPTIONS", "PATCH"};

std::runtime_error refused(const char* method, const std::string& subject, int eresult) {
    return std::runtime_error(std::string(method) + " for " + subject + " refused with EResult " +
                              std::to_string(eresult));
}

template <class Response>
Response call(cm::Client& client, const char* method, const google::protobuf::MessageLite& request,
              const std::string& subject) {
    cm::Packet packet = client.call_service(method, request, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw refused(method, subject, packet.eresult());
    }
    return packet.parse<Response>();
}

} // namespace

CloudListing CloudService::list(std::uint32_t app_id) {
    CCloud_GetAppFileChangelist_Request request;
    request.set_appid(app_id);
    request.set_synced_change_number(0);
    auto response = call<CCloud_GetAppFileChangelist_Response>(
        session_.client(), "Cloud.GetAppFileChangelist#1", request,
        "app " + std::to_string(app_id));
    CloudListing listing;
    listing.change_number = response.current_change_number();
    for (const auto& file : response.files()) {
        CloudFile entry;
        std::string prefix;
        if (file.has_path_prefix_index() &&
            std::cmp_less(file.path_prefix_index(), response.path_prefixes_size())) {
            prefix = response.path_prefixes(static_cast<int>(file.path_prefix_index()));
        }
        entry.path = prefix + file.file_name();
        entry.sha = file.sha_file();
        entry.timestamp = file.time_stamp();
        entry.size = file.raw_file_size();
        entry.platforms = file.platforms_to_sync();
        entry.persist_state = static_cast<int>(file.persist_state());
        listing.files.push_back(std::move(entry));
    }
    return listing;
}

std::string CloudService::download(std::uint32_t app_id, const CloudFile& file) {
    return download(http_, app_id, file);
}

void CloudService::download_all(std::uint32_t app_id, const std::vector<const CloudFile*>& files,
                                const std::function<void(const CloudFile&, std::string)>& take) {
    struct Fetched {
        const CloudFile* file = nullptr;
        std::string contents;
        std::exception_ptr failure;
    };
    std::mutex mutex;
    std::condition_variable arrived;
    std::deque<Fetched> ready;
    std::atomic<std::size_t> next{0};
    // Each is waited for when the function ends. The NDK's libc++ has no jthread.
    std::vector<std::future<void>> workers;
    const std::size_t count = std::min(kDownloadsAtOnce, files.size());
    workers.reserve(count);
    // A failure leaves the rest unfetched.
    struct Rest {
        std::atomic<std::size_t>& next;
        std::size_t end;
        ~Rest() {
            next = end;
        }
    } const rest{next, files.size()};
    for (std::size_t i = 0; i < count; ++i) {
        workers.push_back(std::async(std::launch::async, [&] {
            net::HttpClient http;
            for (std::size_t at = next++; at < files.size(); at = next++) {
                Fetched fetched{.file = files[at], .contents = {}, .failure = {}};
                try {
                    fetched.contents = download(http, app_id, *files[at]);
                } catch (...) {
                    fetched.failure = std::current_exception();
                }
                const std::lock_guard lock(mutex);
                ready.push_back(std::move(fetched));
                arrived.notify_one();
            }
        }));
    }
    for (std::size_t taken = 0; taken < files.size(); ++taken) {
        std::unique_lock lock(mutex);
        arrived.wait(lock, [&ready] {
            return !ready.empty();
        });
        Fetched fetched = std::move(ready.front());
        ready.pop_front();
        lock.unlock();
        if (fetched.failure) {
            std::rethrow_exception(fetched.failure);
        }
        take(*fetched.file, std::move(fetched.contents));
    }
}

std::string CloudService::download(net::HttpClient& http, std::uint32_t app_id,
                                   const CloudFile& file) {
    CCloud_ClientFileDownload_Request request;
    request.set_appid(app_id);
    request.set_filename(file.path);
    auto response = call<CCloud_ClientFileDownload_Response>(
        session_.client(), "Cloud.ClientFileDownload#1", request, file.path);
    if (response.encrypted()) {
        throw std::runtime_error("cloud file " + file.path + " is encrypted; not supported");
    }
    net::HttpHeaders headers;
    for (const auto& header : response.request_headers()) {
        headers.emplace_back(header.name(), header.value());
    }
    std::string url = std::string(response.use_https() ? "https://" : "http://") +
                      response.url_host() + response.url_path();
    net::HttpResponse body = http.get(url, kTransferTimeout, headers);
    if (body.status != kHttpOk) {
        throw std::runtime_error("cloud file " + file.path + ": HTTP " +
                                 std::to_string(body.status));
    }
    std::string contents = std::move(body.body);
    // A stored size below the raw size means Steam keeps the file as a one-entry ZIP.
    if (response.file_size() != response.raw_file_size()) {
        std::vector<std::uint8_t> unzipped;
        std::string error;
        if (!lucent::zip::read_single_entry(
                std::span(reinterpret_cast<const std::uint8_t*>(contents.data()), contents.size()),
                unzipped, error)) {
            throw std::runtime_error("cloud file " + file.path + ": " + error);
        }
        contents.assign(unzipped.begin(), unzipped.end());
    }
    if (contents.size() != response.raw_file_size() || crypto::sha1(contents) != file.sha) {
        throw std::runtime_error("cloud file " + file.path +
                                 " does not match its size or SHA-1 in the listing");
    }
    return contents;
}

void CloudService::upload(std::uint32_t app_id, std::uint64_t batch_id, const Upload& file) {
    std::string sha = crypto::sha1(file.contents);
    auto size = static_cast<std::uint32_t>(file.contents.size());
    CCloud_ClientBeginFileUpload_Request begin;
    begin.set_appid(app_id);
    // Sent uncompressed: equal sizes tell Steam the body is the file itself.
    begin.set_file_size(size);
    begin.set_raw_file_size(size);
    begin.set_file_sha(sha);
    begin.set_time_stamp(file.timestamp);
    begin.set_filename(file.path);
    begin.set_platforms_to_sync(file.platforms);
    begin.set_cell_id(session_.cell_id());
    begin.set_can_encrypt(false);
    begin.set_upload_batch_id(batch_id);
    auto blocks = call<CCloud_ClientBeginFileUpload_Response>(
        session_.client(), "Cloud.ClientBeginFileUpload#1", begin, file.path);

    std::string failure;
    if (blocks.encrypt_file()) {
        failure = "Steam asked for an encrypted upload; not supported";
    }
    for (const auto& block : blocks.block_requests()) {
        if (!failure.empty()) {
            break;
        }
        std::string body =
            block.has_explicit_body_data()
                ? block.explicit_body_data()
                : file.contents.substr(block.block_offset(), block.has_block_length()
                                                                 ? block.block_length()
                                                                 : file.contents.size());
        if (block.http_method() <= 0 ||
            std::cmp_greater_equal(block.http_method(), kHttpMethods.size())) {
            failure = "unknown HTTP method " + std::to_string(block.http_method());
            break;
        }
        net::HttpHeaders headers;
        for (const auto& header : block.request_headers()) {
            headers.emplace_back(header.name(), header.value());
        }
        std::string url = std::string(block.use_https() ? "https://" : "http://") +
                          block.url_host() + block.url_path();
        try {
            net::HttpResponse response =
                http_.send(kHttpMethods.at(static_cast<std::size_t>(block.http_method())), url,
                           body, kTransferTimeout, headers);
            if (response.status < kHttpOk || response.status > kHttpLastSuccess) {
                failure = "HTTP " + std::to_string(response.status);
            }
        } catch (const std::runtime_error& error) {
            failure = error.what();
        }
    }
    // Steam refuses later uploads of a begun file that was never committed, so a failed transfer
    // is committed too, as failed.
    CCloud_ClientCommitFileUpload_Request commit;
    commit.set_transfer_succeeded(failure.empty());
    commit.set_appid(app_id);
    commit.set_file_sha(sha);
    commit.set_filename(file.path);
    auto committed = call<CCloud_ClientCommitFileUpload_Response>(
        session_.client(), "Cloud.ClientCommitFileUpload#1", commit, file.path);
    if (!failure.empty()) {
        throw std::runtime_error("upload of " + file.path + " failed: " + failure);
    }
    if (!committed.file_committed()) {
        throw std::runtime_error("Steam did not commit the upload of " + file.path);
    }
    lucent::info("cloud", "{}: uploaded, {} bytes", file.path, size);
}

void CloudService::write(std::uint32_t app_id, std::uint64_t build_id,
                         const std::vector<Upload>& uploads,
                         const std::vector<std::string>& deletes) {
    std::string subject = "app " + std::to_string(app_id);
    CCloud_BeginAppUploadBatch_Request begin;
    begin.set_appid(app_id);
    begin.set_machine_name(account::kMachineName);
    for (const Upload& file : uploads) {
        begin.add_files_to_upload(file.path);
    }
    for (const std::string& path : deletes) {
        begin.add_files_to_delete(path);
    }
    begin.set_client_id(session_.client_instance_id());
    begin.set_app_build_id(build_id);
    auto batch = call<CCloud_BeginAppUploadBatch_Response>(
        session_.client(), "Cloud.BeginAppUploadBatch#1", begin, subject);
    lucent::info("cloud", "app {}: upload batch {} begun at change {}: {} uploads, {} deletes",
                 app_id, batch.batch_id(), batch.app_change_number(), uploads.size(),
                 deletes.size());

    int result = cm::kResultOk;
    std::string failure;
    try {
        for (const Upload& file : uploads) {
            upload(app_id, batch.batch_id(), file);
        }
        for (const std::string& path : deletes) {
            CCloud_ClientDeleteFile_Request remove;
            remove.set_appid(app_id);
            remove.set_filename(path);
            // The game deleted it: Steam's FileDelete is an explicit delete.
            remove.set_is_explicit_delete(true);
            remove.set_upload_batch_id(batch.batch_id());
            call<CCloud_ClientDeleteFile_Response>(session_.client(), "Cloud.ClientDeleteFile#1",
                                                   remove, path);
            lucent::info("cloud", "{}: deleted in the cloud", path);
        }
    } catch (const std::runtime_error& error) {
        result = cm::kResultFail;
        failure = error.what();
    }
    CCloud_CompleteAppUploadBatch_Request complete;
    complete.set_appid(app_id);
    complete.set_batch_id(batch.batch_id());
    complete.set_batch_eresult(static_cast<std::uint32_t>(result));
    call<CCloud_CompleteAppUploadBatch_Response>(
        session_.client(), "Cloud.CompleteAppUploadBatchBlocking#1", complete, subject);
    if (!failure.empty()) {
        throw std::runtime_error(failure);
    }
}

const char* pending_operation_name(int operation) {
    static_assert(k_ECloudPendingRemoteOperationAppSessionSuspended == 4);
    constexpr std::array<const char*, 5> kNames = {"none", "app session active",
                                                   "upload in progress", "upload pending",
                                                   "app session suspended"};
    return operation >= 0 && std::cmp_less(operation, kNames.size()) ? kNames.at(operation)
                                                                     : "unknown";
}

LaunchIntent CloudService::signal_launch_intent(std::uint32_t app_id, bool ignore_pending) {
    constexpr const char* kMethod = "Cloud.SignalAppLaunchIntent#1";
    CCloud_AppLaunchIntent_Request request;
    request.set_appid(app_id);
    request.set_client_id(session_.client_instance_id());
    request.set_machine_name(account::kMachineName);
    request.set_ignore_pending_operations(ignore_pending);
    request.set_os_type(account::kOsTypeLinuxUnknown);
    cm::Packet packet = session_.client().call_service(kMethod, request, true, kCallTimeout);
    LaunchIntent intent;
    intent.held = !ignore_pending && packet.eresult() == cm::kResultTooManyPending;
    if (packet.eresult() != cm::kResultOk && !intent.held) {
        throw refused(kMethod, "app " + std::to_string(app_id), packet.eresult());
    }
    auto response = packet.parse<CCloud_AppLaunchIntent_Response>();
    for (const auto& operation : response.pending_remote_operations()) {
        intent.pending.push_back(PendingOperation{static_cast<int>(operation.operation()),
                                                  operation.machine_name(),
                                                  operation.time_last_updated()});
    }
    return intent;
}

void CloudService::signal_exit_sync_done(std::uint32_t app_id, bool uploads_completed,
                                         bool uploads_required) {
    CCloud_AppExitSyncDone_Notification notification;
    notification.set_appid(app_id);
    notification.set_client_id(session_.client_instance_id());
    notification.set_uploads_completed(uploads_completed);
    notification.set_uploads_required(uploads_required);
    session_.client().notify_service("Cloud.SignalAppExitSyncDone#1", notification);
}

void CloudService::report_conflict_resolution(std::uint32_t app_id, bool chose_local_files) {
    CCloud_ClientConflictResolution_Notification notification;
    notification.set_appid(app_id);
    notification.set_chose_local_files(chose_local_files);
    session_.client().notify_service("Cloud.ClientConflictResolution#1", notification);
}

} // namespace fumarole::cloud
