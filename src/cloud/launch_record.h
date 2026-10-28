#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

namespace fumarole::cloud {

// The client instance that signalled an app's launch to Steam Cloud, kept until the exit sync so
// the post-exit sign-in continues that instance (`AppUserData::launch_record`).
class LaunchRecord {
  public:
    explicit LaunchRecord(std::filesystem::path path) : path_(std::move(path)) {
    }

    void save(std::uint64_t client_instance_id) const;
    std::optional<std::uint64_t> load() const;
    void clear() const;

  private:
    std::filesystem::path path_;
};

} // namespace fumarole::cloud
