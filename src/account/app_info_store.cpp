#include "account/app_info_store.h"

#include "crypto/hex.h"
#include "crypto/sha1.h"
#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "net/gunzip.h"
#include "net/http_client.h"

#include <lucent/log.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace fumarole::account {

namespace {

constexpr std::size_t kFetchers = 12;
constexpr auto kFetchTimeout = std::chrono::seconds(20);

// The checksum leaves out the NUL the text ends with.
bool is_version(std::string_view text, const AppInfoVersion& version) {
    if (text.ends_with('\0')) {
        text.remove_suffix(1);
    }
    return crypto::sha1(text) == version.sha;
}

// The version's text; absent when the host does not have it. Throws when the host cannot be asked.
std::optional<std::string> fetch_one(net::HttpClient& http, const std::string& host,
                                     const AppInfoVersion& version) {
    const net::HttpResponse answer = http.get(host + "/appinfo/" + std::to_string(version.app_id) +
                                                  "/sha/" + crypto::to_hex(version.sha) + ".txt.gz",
                                              kFetchTimeout);
    if (answer.status == 404) {
        return std::nullopt;
    }
    if (answer.status != 200) {
        throw std::runtime_error("HTTP " + std::to_string(answer.status));
    }
    std::string text = net::gunzip(answer.body, version.size);
    return is_version(text, version) ? std::optional(std::move(text)) : std::nullopt;
}

} // namespace

AppInfoStore::AppInfoStore(std::filesystem::path dir, std::string host)
    : dir_(std::move(dir)), host_(std::move(host)) {
}

std::filesystem::path AppInfoStore::file_of(std::uint32_t app_id) const {
    return dir_ / (std::to_string(app_id) + ".vdf");
}

std::optional<std::string> AppInfoStore::kept(const AppInfoVersion& version) const {
    const std::filesystem::path file = file_of(version.app_id);
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) {
        return std::nullopt;
    }
    std::string text = fs::read_file(file);
    return is_version(text, version) ? std::optional(std::move(text)) : std::nullopt;
}

void AppInfoStore::keep(const AppInfoVersion& version, std::string_view text) const {
    if (!is_version(text, version)) {
        return;
    }
    try {
        std::filesystem::create_directories(dir_);
        fs::write_file_atomically(file_of(version.app_id), text, fs::kSharedFile);
    } catch (const std::exception& failure) {
        lucent::warn("appinfo", "app {}: not kept: {}", version.app_id, failure.what());
    }
}

std::map<std::uint32_t, std::string>
AppInfoStore::fetch(std::span<const AppInfoVersion> versions) const {
    std::map<std::uint32_t, std::string> texts;
    std::mutex mutex;
    std::atomic<std::size_t> next{0};
    std::string failure;
    const auto work = [&] {
        net::HttpClient http;
        for (std::size_t i = next++; i < versions.size(); i = next++) {
            try {
                std::optional<std::string> text = fetch_one(http, host_, versions[i]);
                if (!text) {
                    continue;
                }
                keep(versions[i], *text);
                const std::scoped_lock lock(mutex);
                texts.emplace(versions[i].app_id, std::move(*text));
            } catch (const std::exception& refused) {
                const std::scoped_lock lock(mutex);
                failure = "app " + std::to_string(versions[i].app_id) + ": " + refused.what();
            }
        }
    };
    std::vector<std::thread> fetchers;
    for (std::size_t i = 0; i < std::min(kFetchers, versions.size()); ++i) {
        fetchers.emplace_back(work);
    }
    for (std::thread& fetcher : fetchers) {
        fetcher.join();
    }
    if (!failure.empty()) {
        throw std::runtime_error("Steam's app info could not be fetched: " + failure);
    }
    return texts;
}

} // namespace fumarole::account
