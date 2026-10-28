#include "cloud/cloud_service.h"

#include "crypto/sha1.h"

#include <steammessages_cloud.steamclient.pb.h>

#include <lucent/zip.h>

#include <cstdint>
#include <stdexcept>

namespace fumarole::cloud {

namespace {

constexpr auto kCallTimeout = std::chrono::seconds(30);
constexpr auto kDownloadTimeout = std::chrono::seconds(120);
constexpr long kHttpOk = 200;

} // namespace

CloudListing CloudService::list(std::uint32_t app_id) {
    CCloud_GetAppFileChangelist_Request request;
    request.set_appid(app_id);
    request.set_synced_change_number(0);
    cm::Packet packet =
        client_.call_service("Cloud.GetAppFileChangelist#1", request, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("cloud file list of app " + std::to_string(app_id) +
                                 " refused with EResult " + std::to_string(packet.eresult()));
    }
    auto response = packet.parse<CCloud_GetAppFileChangelist_Response>();
    CloudListing listing;
    listing.change_number = response.current_change_number();
    for (const auto& file : response.files()) {
        CloudFile entry;
        std::string prefix;
        if (file.has_path_prefix_index() &&
            std::cmp_less(file.path_prefix_index(), response.path_prefixes_size())) {
            prefix = response.path_prefixes(static_cast<int>(file.path_prefix_index()));
        }
        entry.api_file = prefix.empty();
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
    CCloud_ClientFileDownload_Request request;
    request.set_appid(app_id);
    request.set_filename(file.path);
    cm::Packet packet =
        client_.call_service("Cloud.ClientFileDownload#1", request, true, kCallTimeout);
    if (packet.eresult() != cm::kResultOk) {
        throw std::runtime_error("download of cloud file " + file.path + " refused with EResult " +
                                 std::to_string(packet.eresult()));
    }
    auto response = packet.parse<CCloud_ClientFileDownload_Response>();
    if (response.encrypted()) {
        throw std::runtime_error("cloud file " + file.path + " is encrypted; not supported");
    }
    net::HttpHeaders headers;
    for (const auto& header : response.request_headers()) {
        headers.emplace_back(header.name(), header.value());
    }
    std::string url = std::string(response.use_https() ? "https://" : "http://") +
                      response.url_host() + response.url_path();
    net::HttpResponse body = http_.get(url, kDownloadTimeout, headers);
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

} // namespace fumarole::cloud
