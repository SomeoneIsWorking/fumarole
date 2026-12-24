#include "content/nearby_source.h"

#include "crypto/sha1.h"

#include <lucent/log.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

namespace fumarole::content {

namespace {

constexpr unsigned kFailuresToGiveUp = 5;
constexpr unsigned kMissesToSkipFile = 4;
constexpr std::chrono::seconds kTimeout{20};
constexpr long kPartialContent = 206;

// The manifest's name as a URL path: `/` separators, everything but unreserved characters escaped.
std::string url_path(std::string_view name) {
    constexpr std::string_view kHex = "0123456789ABCDEF";
    constexpr std::string_view kPlain = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                                        "0123456789-._~/";
    std::string out;
    for (const char c : name) {
        const char plain = c == '\\' ? '/' : c;
        if (kPlain.find(plain) != std::string_view::npos) {
            out += plain;
            continue;
        }
        const auto byte = static_cast<unsigned char>(plain);
        out += '%';
        out += kHex[byte >> 4U];
        out += kHex[byte & 0xFU];
    }
    return out;
}

} // namespace

NearbySource::NearbySource(std::string base) : base_(std::move(base)) {
}

bool NearbySource::worth_asking(const std::string& path) {
    if (base_.empty() || failures_ >= kFailuresToGiveUp) {
        return false;
    }
    const std::lock_guard lock(mutex_);
    const auto found = misses_.find(path);
    return found == misses_.end() || found->second < kMissesToSkipFile;
}

void NearbySource::missed(const std::string& path) {
    const std::lock_guard lock(mutex_);
    ++misses_[path];
}

std::optional<std::vector<std::uint8_t>> NearbySource::chunk(net::HttpClient& http,
                                                             std::string_view file,
                                                             std::uint64_t offset,
                                                             const ChunkData& chunk) {
    const std::string path = url_path(file);
    if (chunk.cb_original() == 0 || !worth_asking(path)) {
        return std::nullopt;
    }
    net::HttpResponse answer;
    try {
        const std::uint64_t last = offset + chunk.cb_original() - 1;
        answer =
            http.get(base_ + "/" + path, kTimeout,
                     {{"Range", "bytes=" + std::to_string(offset) + "-" + std::to_string(last)}});
    } catch (const std::exception& error) {
        if (++failures_ == kFailuresToGiveUp) {
            lucent::warn("content", "the nearby copy does not answer, going on with Steam: {}",
                         error.what());
        }
        return std::nullopt;
    }
    if (answer.status >= 500) {
        if (++failures_ == kFailuresToGiveUp) {
            lucent::warn("content", "the nearby copy keeps failing, going on with Steam");
        }
        return std::nullopt;
    }
    failures_ = 0;
    if (answer.status != kPartialContent || answer.body.size() != chunk.cb_original() ||
        crypto::sha1(answer.body) != chunk.sha()) {
        missed(path);
        return std::nullopt;
    }
    return std::vector<std::uint8_t>(answer.body.begin(), answer.body.end());
}

} // namespace fumarole::content
