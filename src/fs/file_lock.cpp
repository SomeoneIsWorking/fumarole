#include "fs/file_lock.h"

#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace fumarole::fs {

#ifdef _WIN32

FileLock::FileLock(const std::filesystem::path& path)
    : handle_(::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, nullptr)) {
    OVERLAPPED whole{};
    if (handle_ == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("cannot open the lock " + path.string());
    }
    if (::LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &whole) == 0) {
        ::CloseHandle(handle_);
        throw std::runtime_error("cannot lock " + path.string());
    }
}

FileLock::~FileLock() {
    ::CloseHandle(handle_);
}

#else

FileLock::FileLock(const std::filesystem::path& path)
    : fd_(::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644)) {
    if (fd_ < 0) {
        throw std::runtime_error("cannot open the lock " + path.string());
    }
    if (::flock(fd_, LOCK_EX) != 0) {
        ::close(fd_);
        throw std::runtime_error("cannot lock " + path.string());
    }
}

FileLock::~FileLock() {
    ::close(fd_);
}

#endif

} // namespace fumarole::fs
