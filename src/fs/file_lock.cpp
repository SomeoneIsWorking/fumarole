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

namespace {

#ifdef _WIN32

HANDLE open_lock(const std::filesystem::path& path) {
    HANDLE handle = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("cannot open the lock " + path.string());
    }
    return handle;
}

bool take(HANDLE handle, DWORD flags) {
    OVERLAPPED whole{};
    return ::LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK | flags, 0, 1, 0, &whole) != 0;
}

#else

int open_lock(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) {
        throw std::runtime_error("cannot open the lock " + path.string());
    }
    return fd;
}

#endif

} // namespace

#ifdef _WIN32

FileLock::FileLock(const std::filesystem::path& path)
    : handle_(open_lock(path)), held_(take(handle_, 0)) {
    if (!held_) {
        ::CloseHandle(handle_);
        throw std::runtime_error("cannot lock " + path.string());
    }
}

FileLock::FileLock(const std::filesystem::path& path, std::try_to_lock_t /*try_to_lock*/)
    : handle_(open_lock(path)), held_(take(handle_, LOCKFILE_FAIL_IMMEDIATELY)) {
}

FileLock::~FileLock() {
    ::CloseHandle(handle_);
}

#else

FileLock::FileLock(const std::filesystem::path& path)
    : fd_(open_lock(path)), held_(::flock(fd_, LOCK_EX) == 0) {
    if (!held_) {
        ::close(fd_);
        throw std::runtime_error("cannot lock " + path.string());
    }
}

FileLock::FileLock(const std::filesystem::path& path, std::try_to_lock_t /*try_to_lock*/)
    : fd_(open_lock(path)), held_(::flock(fd_, LOCK_EX | LOCK_NB) == 0) {
}

FileLock::~FileLock() {
    ::close(fd_);
}

#endif

} // namespace fumarole::fs
