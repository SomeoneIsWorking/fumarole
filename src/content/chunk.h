#pragma once

#include "content/manifest.h"

#include <cstdint>
#include <span>
#include <vector>

namespace fumarole::content {

// Adler-32 seeded with 0, as depot chunk checksums use.
std::uint32_t chunk_checksum(std::span<const std::uint8_t> data);

// A chunk as the content server sends it: decrypted with the depot key, decompressed (VZip/LZMA,
// VZstd or PKZip), then checked against the manifest's size and checksum. Throws on any mismatch.
std::vector<std::uint8_t> decode_chunk(std::span<const std::uint8_t> encrypted,
                                       std::span<const std::uint8_t, crypto::kSymmetricKeySize> key,
                                       const ChunkData& chunk);

} // namespace fumarole::content
