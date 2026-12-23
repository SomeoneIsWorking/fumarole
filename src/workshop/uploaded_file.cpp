#include "workshop/uploaded_file.h"

#include <lucent/log.h>

#include <chrono>
#include <exception>
#include <stdexcept>
#include <utility>

namespace fumarole::workshop {

namespace {

constexpr auto kFileTimeout = std::chrono::minutes(30);
// cdn.steamusercontent.com refuses about one TLS handshake in twenty, to any client.
constexpr int kConnectAttempts = 4;

net::HttpResponse get(net::HttpClient& http, const std::string& url) {
    for (int attempt = 1;; ++attempt) {
        try {
            return http.get(url, kFileTimeout);
        } catch (const std::exception& failure) {
            if (attempt == kConnectAttempts) {
                throw;
            }
            lucent::warn("workshop", "attempt {}: {}", attempt, failure.what());
        }
    }
}

} // namespace

std::string fetch_uploaded_file(net::HttpClient& http, const std::string& url, std::uint64_t size) {
    net::HttpResponse response = get(http, url);
    if (response.status != 200) {
        throw std::runtime_error("the file's server answered " + std::to_string(response.status));
    }
    if (size != 0 && response.body.size() != size) {
        throw std::runtime_error("the file is " + std::to_string(response.body.size()) +
                                 " bytes, Steam says " + std::to_string(size));
    }
    return std::move(response.body);
}

} // namespace fumarole::workshop
