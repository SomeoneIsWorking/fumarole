#include "net/tls_roots.h"

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <system_error>

namespace fumarole::net {

namespace {

// The store Android updates since 14, then the system image's.
constexpr std::array<const char*, 2> kFolders = {"/apex/com.android.conscrypt/cacerts",
                                                 "/system/etc/security/cacerts"};

} // namespace

void use_system_roots(void* curl) {
    const auto* const folder = std::ranges::find_if(kFolders, [](const char* path) {
        std::error_code error;
        return std::filesystem::is_directory(path, error);
    });
    if (folder != kFolders.end()) {
        curl_easy_setopt(static_cast<CURL*>(curl), CURLOPT_CAPATH, *folder);
    }
}

} // namespace fumarole::net
