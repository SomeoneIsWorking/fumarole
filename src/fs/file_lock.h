#pragma once

#include <filesystem>

namespace fumarole::fs {

// The one holder of a lock file among this device's processes, for the object's life: the
// constructor waits for its turn. A game under Wine and the host hold separate locks on Windows
// and POSIX terms.
class FileLock {
  public:
    explicit FileLock(const std::filesystem::path& path);
    ~FileLock();
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

  private:
#ifdef _WIN32
    void* handle_;
#else
    int fd_;
#endif
};

} // namespace fumarole::fs
