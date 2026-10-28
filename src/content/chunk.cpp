#include "content/chunk.h"

#include <lucent/zip.h>
#include <lzma.h>
#include <zlib.h>
#include <zstd.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

namespace fumarole::content {

namespace {

// VZip: "VZ" 'a', 4 bytes CRC or timestamp, 5 bytes LZMA properties, LZMA data, then a footer of
// CRC32, decompressed size and "zv".
constexpr size_t kVZipHeader = 7;
constexpr size_t kLzmaProperties = 5;
constexpr size_t kVZipFooter = 10;
// VZstd: "VSZa", 4 bytes CRC32, a zstd frame, then a footer of CRC32, decompressed size, 4 unknown
// bytes and "zsv".
constexpr size_t kVZstdHeader = 8;
constexpr size_t kVZstdFooter = 15;

std::uint32_t read_u32(std::span<const std::uint8_t> bytes, size_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, 4);
    return value;
}

bool starts_with(std::span<const std::uint8_t> bytes, std::string_view magic) {
    return bytes.size() >= magic.size() &&
           std::memcmp(bytes.data(), magic.data(), magic.size()) == 0;
}

struct FreeFilterOptions {
    void operator()(void* options) const {
        // liblzma allocates filter options with malloc.
        std::free(options);
    }
};

std::vector<std::uint8_t> unpack_vzip(std::span<const std::uint8_t> data, std::uint32_t expected) {
    if (data.size() < kVZipHeader + kLzmaProperties + kVZipFooter || data[2] != 'a' ||
        data[data.size() - 2] != 'z' || data[data.size() - 1] != 'v') {
        throw std::runtime_error("chunk is not a VZip frame");
    }
    std::uint32_t size = read_u32(data, data.size() - kVZipFooter + 4);
    if (size != expected) {
        throw std::runtime_error("VZip size " + std::to_string(size) + " differs from manifest " +
                                 std::to_string(expected));
    }
    lzma_filter filters[2]{};
    filters[0].id = LZMA_FILTER_LZMA1EXT;
    filters[1].id = LZMA_VLI_UNKNOWN;
    if (lzma_properties_decode(&filters[0], nullptr, data.data() + kVZipHeader, kLzmaProperties) !=
        LZMA_OK) {
        throw std::runtime_error("VZip LZMA properties are invalid");
    }
    std::unique_ptr<void, FreeFilterOptions> owned(filters[0].options);
    auto* options = static_cast<lzma_options_lzma*>(filters[0].options);
    options->ext_flags = LZMA_LZMA1EXT_ALLOW_EOPM;
    options->ext_size_low = size;
    options->ext_size_high = 0;

    std::vector<std::uint8_t> out(size);
    std::span<const std::uint8_t> packed = data.subspan(
        kVZipHeader + kLzmaProperties, data.size() - kVZipHeader - kLzmaProperties - kVZipFooter);
    size_t in_pos = 0;
    size_t out_pos = 0;
    lzma_ret rc = lzma_raw_buffer_decode(filters, nullptr, packed.data(), &in_pos, packed.size(),
                                         out.data(), &out_pos, out.size());
    if (rc != LZMA_OK || out_pos != size) {
        throw std::runtime_error("VZip LZMA stream did not decode (lzma_ret " +
                                 std::to_string(static_cast<int>(rc)) + ")");
    }
    return out;
}

std::vector<std::uint8_t> unpack_vzstd(std::span<const std::uint8_t> data, std::uint32_t expected) {
    if (data.size() < kVZstdHeader + kVZstdFooter || data[data.size() - 3] != 'z' ||
        data[data.size() - 2] != 's' || data[data.size() - 1] != 'v') {
        throw std::runtime_error("chunk is not a VZstd frame");
    }
    std::uint32_t size = read_u32(data, data.size() - kVZstdFooter + 4);
    if (size != expected) {
        throw std::runtime_error("VZstd size " + std::to_string(size) + " differs from manifest " +
                                 std::to_string(expected));
    }
    std::vector<std::uint8_t> out(size);
    size_t written = ZSTD_decompress(out.data(), out.size(), data.data() + kVZstdHeader,
                                     data.size() - kVZstdHeader - kVZstdFooter);
    if (ZSTD_isError(written) != 0U || written != size) {
        throw std::runtime_error(
            std::string("VZstd frame did not decode: ") +
            (ZSTD_isError(written) != 0U ? ZSTD_getErrorName(written) : "short output"));
    }
    return out;
}

std::vector<std::uint8_t> unpack_zip(std::span<const std::uint8_t> data) {
    std::vector<std::uint8_t> out;
    std::string error;
    if (!lucent::zip::read_single_entry(data, out, error)) {
        throw std::runtime_error("PKZip chunk did not unpack: " + error);
    }
    return out;
}

} // namespace

std::uint32_t chunk_checksum(std::span<const std::uint8_t> data) {
    return static_cast<std::uint32_t>(::adler32(0L, data.data(), static_cast<uInt>(data.size())));
}

std::vector<std::uint8_t> decode_chunk(std::span<const std::uint8_t> encrypted,
                                       std::span<const std::uint8_t, crypto::kSymmetricKeySize> key,
                                       const ChunkData& chunk) {
    std::vector<std::uint8_t> plain = crypto::symmetric_decrypt(encrypted, key);
    std::vector<std::uint8_t> data;
    if (starts_with(plain, "VSZa")) {
        data = unpack_vzstd(plain, chunk.cb_original());
    } else if (starts_with(plain, "VZa")) {
        data = unpack_vzip(plain, chunk.cb_original());
    } else if (starts_with(plain, "PK\x03\x04")) {
        data = unpack_zip(plain);
    } else {
        throw std::runtime_error("chunk has an unknown compression header");
    }
    if (data.size() != chunk.cb_original()) {
        throw std::runtime_error("chunk decompressed to " + std::to_string(data.size()) +
                                 " bytes, manifest says " + std::to_string(chunk.cb_original()));
    }
    if (chunk_checksum(data) != chunk.crc()) {
        throw std::runtime_error("chunk checksum mismatch");
    }
    return data;
}

} // namespace fumarole::content
