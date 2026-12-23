#include "fs/folder_copy.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>

namespace fumarole::fs {

namespace {

constexpr std::size_t kBlock = std::size_t{4} << 20U;
constexpr const char* kPartSuffix = ".fumarole-part";

class Descriptor {
  public:
    Descriptor(const std::filesystem::path& path, int flags)
        : path_(path), fd_(::open(path.c_str(), flags, 0644)) {
        if (fd_ < 0) {
            fail("open");
        }
    }
    ~Descriptor() {
        ::close(fd_);
    }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;

    // Fills `block` unless the file ends first; the bytes read.
    std::span<const char> read(std::vector<char>& block) const {
        std::size_t filled = 0;
        while (filled < block.size()) {
            const ssize_t got = ::read(fd_, block.data() + filled, block.size() - filled);
            if (got < 0 && errno == EINTR) {
                continue;
            }
            if (got < 0) {
                fail("read");
            }
            if (got == 0) {
                break;
            }
            filled += static_cast<std::size_t>(got);
        }
        return {block.data(), filled};
    }

    void write(std::span<const char> bytes) const {
        while (!bytes.empty()) {
            const ssize_t put = ::write(fd_, bytes.data(), bytes.size());
            if (put < 0 && errno == EINTR) {
                continue;
            }
            if (put < 0) {
                fail("write");
            }
            bytes = bytes.subspan(static_cast<std::size_t>(put));
        }
    }

    // Onto the disk, and out of memory where the system allows, so a read after it asks the disk.
    void sync() const {
        if (::fsync(fd_) != 0) {
            fail("sync");
        }
#ifdef POSIX_FADV_DONTNEED
        ::posix_fadvise(fd_, 0, 0, POSIX_FADV_DONTNEED);
#endif
    }

  private:
    [[noreturn]] void fail(const char* what) const {
        throw std::runtime_error(std::string("cannot ") + what + " " + path_.string() + ": " +
                                 std::strerror(errno));
    }

    std::filesystem::path path_;
    int fd_;
};

bool same_bytes(const std::filesystem::path& a, const std::filesystem::path& b,
                const BytesPassed& passed) {
    const Descriptor first(a, O_RDONLY | O_CLOEXEC);
    const Descriptor second(b, O_RDONLY | O_CLOEXEC);
    std::vector<char> one(kBlock);
    std::vector<char> two(kBlock);
    while (true) {
        const std::span<const char> left = first.read(one);
        const std::span<const char> right = second.read(two);
        if (!std::ranges::equal(left, right)) {
            return false;
        }
        if (left.empty()) {
            return true;
        }
        passed(left.size());
    }
}

void copy_file(const std::filesystem::path& from, const std::filesystem::path& to,
               const BytesPassed& passed) {
    std::filesystem::path part = to;
    part += kPartSuffix;
    std::filesystem::remove(part);
    {
        const Descriptor in(from, O_RDONLY | O_CLOEXEC);
        const Descriptor out(part, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC);
        std::vector<char> block(kBlock);
        while (true) {
            const std::span<const char> bytes = in.read(block);
            if (bytes.empty()) {
                break;
            }
            out.write(bytes);
            passed(bytes.size());
        }
        out.sync();
    }
    if (!same_bytes(from, part, passed)) {
        std::filesystem::remove(part);
        throw std::runtime_error(to.string() + " did not read back as it was written");
    }
    std::filesystem::last_write_time(part, std::filesystem::last_write_time(from));
    // A drive without permission bits (exFAT) refuses these and gives every file its own.
    std::error_code error;
    std::filesystem::permissions(part, std::filesystem::status(from).permissions(), error);
    std::filesystem::rename(part, to);
}

} // namespace

std::vector<FolderEntry> list_folder(const std::filesystem::path& folder) {
    std::vector<FolderEntry> entries;
    for (const auto& found : std::filesystem::recursive_directory_iterator(folder)) {
        FolderEntry entry;
        entry.path = found.path().lexically_relative(folder);
        entry.type = found.symlink_status().type();
        if (entry.type == std::filesystem::file_type::regular) {
            entry.size = found.file_size();
            entry.modified = found.last_write_time();
        }
        entries.push_back(std::move(entry));
    }
    std::ranges::sort(entries, {}, &FolderEntry::path);
    return entries;
}

bool same_entry(const std::filesystem::path& from, const std::filesystem::path& to,
                const FolderEntry& entry, const BytesPassed& passed) {
    const std::filesystem::path there = to / entry.path;
    if (std::filesystem::symlink_status(there).type() != entry.type) {
        return false;
    }
    if (entry.type == std::filesystem::file_type::symlink) {
        return std::filesystem::read_symlink(there) ==
               std::filesystem::read_symlink(from / entry.path);
    }
    return entry.type != std::filesystem::file_type::regular ||
           (std::filesystem::file_size(there) == entry.size &&
            same_bytes(from / entry.path, there, passed));
}

void copy_entry(const std::filesystem::path& from, const std::filesystem::path& to,
                const FolderEntry& entry, const BytesPassed& passed) {
    const std::filesystem::path there = to / entry.path;
    switch (entry.type) {
    case std::filesystem::file_type::directory:
        std::filesystem::create_directories(there);
        return;
    case std::filesystem::file_type::symlink:
        std::filesystem::remove(there);
        std::filesystem::copy_symlink(from / entry.path, there);
        return;
    case std::filesystem::file_type::regular:
        copy_file(from / entry.path, there, passed);
        return;
    default:
        throw std::runtime_error((from / entry.path).string() +
                                 " is neither a file, a folder nor a link");
    }
}

bool same_drive(const std::filesystem::path& a, const std::filesystem::path& b) {
    struct stat first{};
    struct stat second{};
    return ::stat(a.c_str(), &first) == 0 && ::stat(b.c_str(), &second) == 0 &&
           first.st_dev == second.st_dev;
}

bool remove_copied(const std::filesystem::path& folder, const std::filesystem::path& copy) {
    if (!std::filesystem::exists(folder)) {
        return true;
    }
    const std::vector<FolderEntry> entries = list_folder(folder);
    for (const FolderEntry& entry : entries) {
        const bool copied =
            std::filesystem::exists(std::filesystem::symlink_status(copy / entry.path)) ||
            entry.path.native().ends_with(kPartSuffix);
        if (entry.type != std::filesystem::file_type::directory && copied) {
            std::filesystem::remove(folder / entry.path);
        }
    }
    for (const FolderEntry& entry : std::views::reverse(entries)) {
        const std::filesystem::path directory = folder / entry.path;
        if (entry.type == std::filesystem::file_type::directory &&
            std::filesystem::is_empty(directory)) {
            std::filesystem::remove(directory);
        }
    }
    if (!std::filesystem::is_empty(folder)) {
        return false;
    }
    std::filesystem::remove(folder);
    return true;
}

} // namespace fumarole::fs
