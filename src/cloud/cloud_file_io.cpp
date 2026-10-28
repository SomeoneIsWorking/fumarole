#include "cloud/cloud_file_io.h"

#include "fs/atomic_file.h"

#include <chrono>

namespace fumarole::cloud {

namespace {

// Through the clocks' current offset: clock_cast would pull in the MSVC CRT's leap-second tables.
std::chrono::system_clock::duration file_to_system_offset() {
    return std::chrono::duration_cast<std::chrono::system_clock::duration>(
               std::chrono::system_clock::now().time_since_epoch()) -
           std::chrono::duration_cast<std::chrono::system_clock::duration>(
               std::filesystem::file_time_type::clock::now().time_since_epoch());
}

} // namespace

void write_cloud_file(const std::filesystem::path& path, std::string_view contents,
                      std::uint64_t timestamp) {
    std::filesystem::create_directories(path.parent_path());
    fs::write_file_atomically(path, contents, fs::kPrivateFile);
    auto since_epoch = std::chrono::duration_cast<std::chrono::system_clock::duration>(
                           std::chrono::seconds(timestamp)) -
                       file_to_system_offset();
    std::filesystem::last_write_time(
        path,
        std::filesystem::file_time_type(
            std::chrono::duration_cast<std::filesystem::file_time_type::duration>(since_epoch)));
}

std::uint64_t file_timestamp(const std::filesystem::path& path) {
    auto since_epoch = std::chrono::duration_cast<std::chrono::system_clock::duration>(
                           std::filesystem::last_write_time(path).time_since_epoch()) +
                       file_to_system_offset();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(since_epoch).count());
}

} // namespace fumarole::cloud
