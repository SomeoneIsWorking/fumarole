#pragma once

#include <filesystem>
#include <mutex>

namespace fumarole::fs {

// The one holder of a lock file among this device's processes, for the object's life: the
// constructor waits for its turn. A game under Wine and the host hold separate locks on Windows
// and POSIX terms.
class FileLock {
  public:
    explicit FileLock(const std::filesystem::path& path);
    // Does not wait: `held()` is false when another process has the lock.
    FileLock(const std::filesystem::path& path, std::try_to_lock_t /*try_to_lock*/);
    ~FileLock();
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

    bool held() const {
        return held_;
    }

  private:
#ifdef _WIN32
    void* handle_;
#else
    int fd_;
#endif
    bool held_ = false;
};

} // namespace fumarole::fs
