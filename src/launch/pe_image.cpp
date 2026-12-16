#include "launch/pe_image.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>

namespace fumarole::launch {

namespace {

constexpr std::streamoff kNewHeaderOffsetField = 0x3c;
constexpr std::uint32_t kPeSignature = 0x00004550;
constexpr std::uint16_t kPe32Magic = 0x10b;
constexpr std::uint16_t kPe32PlusMagic = 0x20b;
// Offsets inside the optional header of NumberOfRvaAndSizes and the first data directory.
constexpr std::streamoff kPe32DirectoryCount = 92;
constexpr std::streamoff kPe32PlusDirectoryCount = 108;
constexpr std::uint32_t kClrDirectory = 14;
constexpr std::streamoff kDirectorySize = 8;
// The optional header follows the 4-byte signature and the 20-byte file header.
constexpr std::streamoff kOptionalHeaderOffset = 24;

template <class Value> bool read_at(std::ifstream& file, std::streamoff offset, Value& value) {
    file.seekg(offset);
    std::array<char, sizeof(Value)> bytes{};
    file.read(bytes.data(), bytes.size());
    std::memcpy(&value, bytes.data(), bytes.size());
    return static_cast<bool>(file);
}

// The PE signature offset, or 0 when the file is not a PE.
std::uint32_t pe_offset(std::ifstream& file) {
    std::uint32_t pe = 0;
    std::uint32_t signature = 0;
    if (!read_at(file, kNewHeaderOffsetField, pe) || !read_at(file, pe, signature) ||
        signature != kPeSignature) {
        return 0;
    }
    return pe;
}

constexpr std::streamoff kSectionCountField = 6;
constexpr std::streamoff kOptionalHeaderSizeField = 20;
constexpr std::size_t kSectionHeaderSize = 40;

} // namespace

bool is_dotnet_program(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::uint32_t pe = 0;
    std::uint32_t signature = 0;
    std::uint16_t magic = 0;
    if (!read_at(file, kNewHeaderOffsetField, pe) || !read_at(file, pe, signature) ||
        signature != kPeSignature || !read_at(file, pe + kOptionalHeaderOffset, magic) ||
        (magic != kPe32Magic && magic != kPe32PlusMagic)) {
        return false;
    }
    const std::streamoff count_at =
        pe + kOptionalHeaderOffset +
        (magic == kPe32Magic ? kPe32DirectoryCount : kPe32PlusDirectoryCount);
    std::uint32_t directories = 0;
    std::uint32_t clr_address = 0;
    return read_at(file, count_at, directories) && directories > kClrDirectory &&
           read_at(file, count_at + 4 + (kClrDirectory * kDirectorySize), clr_address) &&
           clr_address != 0;
}

bool has_steamstub(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::uint32_t pe = pe_offset(file);
    std::uint16_t sections = 0;
    std::uint16_t optional_size = 0;
    if (pe == 0 || !read_at(file, pe + kSectionCountField, sections) ||
        !read_at(file, pe + kOptionalHeaderSizeField, optional_size)) {
        return false;
    }
    const std::streamoff table = pe + kOptionalHeaderOffset + optional_size;
    for (std::uint16_t i = 0; i < sections; ++i) {
        std::array<char, 8> name{};
        if (!read_at(file, table + static_cast<std::streamoff>(i) * kSectionHeaderSize, name)) {
            return false;
        }
        if (std::memcmp(name.data(), ".bind\0\0\0", name.size()) == 0) {
            return true;
        }
    }
    return false;
}

bool is_64bit_program(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::uint32_t pe = pe_offset(file);
    std::uint16_t magic = 0;
    return pe != 0 && read_at(file, pe + kOptionalHeaderOffset, magic) && magic == kPe32PlusMagic;
}

} // namespace fumarole::launch
