#pragma once

#include "cm/client.h"
#include "net/http_client.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::cloud {

// ERemoteStoragePlatform bit of Windows, the platform fumarole runs games for.
inline constexpr std::uint32_t kPlatformWindows = 1U << 0U;

// One file in an app's Steam Cloud, as the changelist describes it.
struct CloudFile {
    // Path prefix (`%WinAppDataLocalLow%...` for Auto-Cloud, empty for ISteamRemoteStorage files)
    // and file name joined.
    std::string path;
    bool api_file = false;
    // Raw SHA-1 of the file's contents.
    std::string sha;
    std::uint64_t timestamp = 0;
    std::uint32_t size = 0;
    std::uint32_t platforms = 0;
    // ECloudStoragePersistState: 0 persisted, 1 forgotten, 2 deleted.
    int persist_state = 0;
};

struct CloudListing {
    std::uint64_t change_number = 0;
    std::vector<CloudFile> files;
};

// The CM side of an app's Steam Cloud (`Cloud.*` service methods), read-only: the full file list
// with Steam's change number, and a file's contents from the URL Steam hands out.
class CloudService {
  public:
    explicit CloudService(cm::Client& client) : client_(client) {
    }

    CloudListing list(std::uint32_t app_id);
    // The file's contents, unzipped when Steam stores it compressed; throws unless the SHA-1
    // matches the listing.
    std::string download(std::uint32_t app_id, const CloudFile& file);

  private:
    cm::Client& client_;
    net::HttpClient http_;
};

} // namespace fumarole::cloud
