#pragma once

#include "steamclient/steam_types.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace fumarole::steamclient {

// ISteamRemoteStorage state between calls: async reads waiting for FileReadAsyncComplete and
// open write streams. Safe to use from any thread.
class RemoteStorageState {
  public:
    void hold_read(SteamAPICall call, std::string bytes);
    std::optional<std::string> take_read(SteamAPICall call);

    // A stream handle (never 0) collecting a file's bytes until it is closed.
    std::uint64_t open_stream(std::string name);
    bool append(std::uint64_t handle, std::string_view bytes);
    // The stream's file name and bytes; nullopt for an unknown handle.
    std::optional<std::pair<std::string, std::string>> close_stream(std::uint64_t handle);

  private:
    std::mutex mutex_;
    std::map<SteamAPICall, std::string> reads_;
    std::map<std::uint64_t, std::pair<std::string, std::string>> streams_;
    std::uint64_t next_stream_ = 1;
};

} // namespace fumarole::steamclient
