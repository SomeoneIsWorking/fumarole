#include "fs/random_access_file.h"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace fumarole::fs {

namespace {

[[noreturn]] void fail(const char* what, const std::filesystem::path& path) {
#ifdef _WIN32
    const auto code = static_cast<int>(::GetLastError());
#else
    const int code = errno;
#endif
    throw std::runtime_error("cannot " + std::string(what) + " " + path.string() + ": " +
                             std::system_category().message(code));
}

} // namespace

#ifdef _WIN32

namespace {

constexpr std::size_t kMaxTransfer = 1U << 30;

OVERLAPPED at_offset(std::uint64_t offset) {
    OVERLAPPED position{};
    position.Offset = static_cast<DWORD>(offset);
    position.OffsetHigh = static_cast<DWORD>(offset >> 32);
    return position;
}

} // namespace

RandomAccessFile::RandomAccessFile(const std::filesystem::path& path)
    : path_(path), handle_(::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)) {
    if (handle_ == INVALID_HANDLE_VALUE) {
        fail("open", path_);
    }
}

RandomAccessFile::~RandomAccessFile() {
    ::CloseHandle(handle_);
}

void RandomAccessFile::resize(std::uint64_t size) const {
    LARGE_INTEGER end;
    end.QuadPart = static_cast<LONGLONG>(size);
    if (::SetFilePointerEx(handle_, end, nullptr, FILE_BEGIN) == 0 ||
        ::SetEndOfFile(handle_) == 0) {
        fail("size", path_);
    }
}

bool RandomAccessFile::read_exact(std::span<std::uint8_t> out, std::uint64_t offset) const {
    while (!out.empty()) {
        OVERLAPPED position = at_offset(offset);
        DWORD count = 0;
        if (::ReadFile(handle_, out.data(), static_cast<DWORD>(std::min(out.size(), kMaxTransfer)),
                       &count, &position) == 0 ||
            count == 0) {
            return false;
        }
        out = out.subspan(count);
        offset += count;
    }
    return true;
}

void RandomAccessFile::write_exact(std::span<const std::uint8_t> data, std::uint64_t offset) const {
    while (!data.empty()) {
        OVERLAPPED position = at_offset(offset);
        DWORD count = 0;
        if (::WriteFile(handle_, data.data(),
                        static_cast<DWORD>(std::min(data.size(), kMaxTransfer)), &count,
                        &position) == 0) {
            fail("write", path_);
        }
        data = data.subspan(count);
        offset += count;
    }
}

#else

RandomAccessFile::RandomAccessFile(const std::filesystem::path& path)
    : path_(path), fd_(::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644)) {
    if (fd_ < 0) {
        fail("open", path_);
    }
}

RandomAccessFile::~RandomAccessFile() {
    ::close(fd_);
}

void RandomAccessFile::resize(std::uint64_t size) const {
    if (::ftruncate(fd_, static_cast<off_t>(size)) != 0) {
        fail("size", path_);
    }
}

bool RandomAccessFile::read_exact(std::span<std::uint8_t> out, std::uint64_t offset) const {
    while (!out.empty()) {
        const ssize_t count = ::pread(fd_, out.data(), out.size(), static_cast<off_t>(offset));
        if (count <= 0) {
            return false;
        }
        out = out.subspan(static_cast<std::size_t>(count));
        offset += static_cast<std::uint64_t>(count);
    }
    return true;
}

void RandomAccessFile::write_exact(std::span<const std::uint8_t> data, std::uint64_t offset) const {
    while (!data.empty()) {
        const ssize_t count = ::pwrite(fd_, data.data(), data.size(), static_cast<off_t>(offset));
        if (count < 0) {
            fail("write", path_);
        }
        data = data.subspan(static_cast<std::size_t>(count));
        offset += static_cast<std::uint64_t>(count);
    }
}

#endif

} // namespace fumarole::fs
