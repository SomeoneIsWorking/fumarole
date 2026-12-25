#include "launch/pe_image.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <utility>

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
constexpr std::streamoff kSectionHeaderSize = 40;

constexpr std::uint32_t kResourceDirectory = 2;
constexpr std::uint32_t kRawDataType = 10;
constexpr std::uint32_t kLargestDataResource = 1U << 20U;
// In a resource directory's entry: the name is a text, or the target another directory.
constexpr std::uint32_t kResourceFlag = 0x80000000;

struct ResourceEntry {
    std::uint32_t name = 0;
    std::uint32_t target = 0;
};

// The file offset of the address `rva`, through the section that holds it.
std::optional<std::streamoff> file_offset(std::ifstream& file, std::uint32_t pe,
                                          std::uint32_t rva) {
    std::uint16_t sections = 0;
    std::uint16_t optional_size = 0;
    if (!read_at(file, pe + kSectionCountField, sections) ||
        !read_at(file, pe + kOptionalHeaderSizeField, optional_size)) {
        return std::nullopt;
    }
    constexpr std::streamoff kAddressField = 12;
    for (std::uint16_t i = 0; i < sections; ++i) {
        // Address in memory, size in the file, offset in the file.
        std::array<std::uint32_t, 3> section{};
        if (!read_at(file,
                     pe + kOptionalHeaderOffset + optional_size + kAddressField +
                         (static_cast<std::streamoff>(i) * kSectionHeaderSize),
                     section)) {
            return std::nullopt;
        }
        if (rva >= section[0] && rva - section[0] < section[1]) {
            return static_cast<std::streamoff>(section[2]) + (rva - section[0]);
        }
    }
    return std::nullopt;
}

// Whether the resource name at `at` (its length, then UTF-16) is `name`.
bool resource_is_named(std::ifstream& file, std::streamoff at, std::string_view name) {
    std::uint16_t length = 0;
    if (!read_at(file, at, length) || length != name.size()) {
        return false;
    }
    for (std::size_t i = 0; i < name.size(); ++i) {
        std::uint16_t letter = 0;
        if (!read_at(file, at + 2 + (static_cast<std::streamoff>(i) * 2), letter) ||
            letter != static_cast<unsigned char>(name[i])) {
            return false;
        }
    }
    return true;
}

// The target of the first entry `matches` accepts in the resource directory at `at`.
template <class Matches>
std::optional<std::uint32_t> resource_entry(std::ifstream& file, std::streamoff at,
                                            const Matches& matches) {
    constexpr std::streamoff kCountsField = 12;
    constexpr std::streamoff kEntries = 16;
    constexpr std::streamoff kResourceEntrySize = sizeof(ResourceEntry);
    std::array<std::uint16_t, 2> counts{};
    if (!read_at(file, at + kCountsField, counts)) {
        return std::nullopt;
    }
    for (std::uint32_t i = 0; i < std::uint32_t{counts[0]} + counts[1]; ++i) {
        ResourceEntry entry;
        if (!read_at(file, at + kEntries + (static_cast<std::streamoff>(i) * kResourceEntrySize),
                     entry)) {
            return std::nullopt;
        }
        if (matches(entry.name)) {
            return entry.target;
        }
    }
    return std::nullopt;
}

constexpr std::streamoff kMachineField = 4;
constexpr std::uint16_t kArm64Machine = 0xaa64;
constexpr std::uint16_t kX64Machine = 0x8664;

} // namespace

std::string processor_of(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    const std::uint32_t pe = pe_offset(file);
    std::uint16_t machine = 0;
    if (pe == 0 || !read_at(file, pe + kMachineField, machine)) {
        return {};
    }
    return machine == kArm64Machine ? "arm64" : machine == kX64Machine ? "x86_64" : "";
}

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

std::optional<std::string> data_resource(const std::filesystem::path& path, std::string_view name) {
    std::ifstream file(path, std::ios::binary);
    const std::uint32_t pe = pe_offset(file);
    std::uint16_t magic = 0;
    if (pe == 0 || !read_at(file, pe + kOptionalHeaderOffset, magic)) {
        return std::nullopt;
    }
    const std::streamoff directories =
        pe + kOptionalHeaderOffset +
        (magic == kPe32Magic ? kPe32DirectoryCount : kPe32PlusDirectoryCount) + 4;
    std::uint32_t resources = 0;
    if (!read_at(file, directories + (kResourceDirectory * kDirectorySize), resources) ||
        resources == 0) {
        return std::nullopt;
    }
    const std::optional<std::streamoff> root = file_offset(file, pe, resources);
    if (!root) {
        return std::nullopt;
    }
    const auto type = resource_entry(file, *root, [](std::uint32_t id) {
        return id == kRawDataType;
    });
    if (!type || (*type & kResourceFlag) == 0) {
        return std::nullopt;
    }
    const auto named =
        resource_entry(file, *root + (*type & ~kResourceFlag), [&](std::uint32_t id) {
            return (id & kResourceFlag) != 0 &&
                   resource_is_named(file, *root + (id & ~kResourceFlag), name);
        });
    if (!named || (*named & kResourceFlag) == 0) {
        return std::nullopt;
    }
    const auto leaf = resource_entry(file, *root + (*named & ~kResourceFlag), [](std::uint32_t) {
        return true;
    });
    // Address and size.
    std::array<std::uint32_t, 2> data{};
    if (!leaf || (*leaf & kResourceFlag) != 0 || !read_at(file, *root + *leaf, data) ||
        data[1] > kLargestDataResource) {
        return std::nullopt;
    }
    const std::optional<std::streamoff> at = file_offset(file, pe, data[0]);
    if (!at) {
        return std::nullopt;
    }
    std::string bytes(data[1], '\0');
    file.seekg(*at);
    file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return file ? std::optional(std::move(bytes)) : std::nullopt;
}

} // namespace fumarole::launch
