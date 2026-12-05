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

} // namespace fumarole::launch
