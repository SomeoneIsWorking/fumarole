#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

namespace fumarole::fs {

// A file read and written at offsets, by several threads at once through a handle each. Throws
// when the file cannot be opened, sized or written.
class RandomAccessFile {
  public:
    // Opens the file, made empty first if there is none.
    explicit RandomAccessFile(const std::filesystem::path& path);
    ~RandomAccessFile();
    RandomAccessFile(const RandomAccessFile&) = delete;
    RandomAccessFile& operator=(const RandomAccessFile&) = delete;

    void resize(std::uint64_t size) const;
    // False when the file ends before `out` is full.
    bool read_exact(std::span<std::uint8_t> out, std::uint64_t offset) const;
    void write_exact(std::span<const std::uint8_t> data, std::uint64_t offset) const;

  private:
    std::filesystem::path path_;
#ifdef _WIN32
    void* handle_;
#else
    int fd_;
#endif
};

} // namespace fumarole::fs
