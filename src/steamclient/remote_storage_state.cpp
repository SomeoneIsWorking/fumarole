#include "steamclient/remote_storage_state.h"

namespace fumarole::steamclient {

void RemoteStorageState::hold_read(SteamAPICall call, std::string bytes) {
    std::lock_guard lock(mutex_);
    reads_[call] = std::move(bytes);
}

std::optional<std::string> RemoteStorageState::take_read(SteamAPICall call) {
    std::lock_guard lock(mutex_);
    auto found = reads_.find(call);
    if (found == reads_.end()) {
        return std::nullopt;
    }
    std::string bytes = std::move(found->second);
    reads_.erase(found);
    return bytes;
}

std::uint64_t RemoteStorageState::open_stream(std::string name) {
    std::lock_guard lock(mutex_);
    std::uint64_t handle = next_stream_++;
    streams_[handle] = {std::move(name), std::string()};
    return handle;
}

bool RemoteStorageState::append(std::uint64_t handle, std::string_view bytes) {
    std::lock_guard lock(mutex_);
    auto found = streams_.find(handle);
    if (found == streams_.end()) {
        return false;
    }
    found->second.second.append(bytes);
    return true;
}

std::optional<std::pair<std::string, std::string>>
RemoteStorageState::close_stream(std::uint64_t handle) {
    std::lock_guard lock(mutex_);
    auto found = streams_.find(handle);
    if (found == streams_.end()) {
        return std::nullopt;
    }
    std::pair<std::string, std::string> stream = std::move(found->second);
    streams_.erase(found);
    return stream;
}

} // namespace fumarole::steamclient
