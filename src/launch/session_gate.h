#pragma once

#include <chrono>
#include <filesystem>
#include <utility>

namespace fumarole::launch {

// The file in which the program that starts the prefix's session beside a launch says how that
// went (`FUMAROLE_PREFIX_GATE`): `up`, or `failed`. An empty path is a prefix nobody else starts.
class SessionGate {
  public:
    // A new prefix's first start can take minutes on slow storage.
    static constexpr std::chrono::milliseconds kTimeout = std::chrono::minutes(6);

    explicit SessionGate(std::filesystem::path file) : file_(std::move(file)) {
    }

    bool is_set() const {
        return !file_.empty();
    }
    // Returns once the session is up. Throws when it failed, when the file is gone (its writer gave
    // the launch up) or after `timeout`.
    void wait(std::chrono::milliseconds timeout = kTimeout) const;

  private:
    std::filesystem::path file_;
};

} // namespace fumarole::launch
