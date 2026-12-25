#pragma once

#include "crypto/symmetric.h"

#include <content_manifest.pb.h>

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace fumarole::content {

// EDepotFileFlag bits of a manifest file mapping.
inline constexpr std::uint32_t kFileFlagReadOnly = 0x8;
inline constexpr std::uint32_t kFileFlagExecutable = 0x20;
inline constexpr std::uint32_t kFileFlagDirectory = 0x40;
inline constexpr std::uint32_t kFileFlagInstallScript = 0x100;
inline constexpr std::uint32_t kFileFlagSymlink = 0x200;

using FileMapping = ContentManifestPayload::FileMapping;
using ChunkData = ContentManifestPayload::FileMapping::ChunkData;

// A depot manifest in its sectioned form (payload, metadata, signature, end marker).
class Manifest {
  public:
    static Manifest parse(std::span<const std::uint8_t> bytes);

    // Replaces base64 AES-encrypted file names and link targets with their clear text.
    void decrypt_names(std::span<const std::uint8_t, crypto::kSymmetricKeySize> depot_key);
    // Payload and metadata sections with clear names, readable again by parse().
    std::string serialize() const;

    // This manifest with only the files `wanted` names (as the manifest spells them).
    Manifest only(std::span<const std::string> wanted) const;

    std::uint32_t depot_id() const {
        return metadata_.depot_id();
    }
    std::uint64_t manifest_id() const {
        return metadata_.gid_manifest();
    }
    bool names_encrypted() const {
        return metadata_.filenames_encrypted();
    }
    std::uint64_t original_size() const {
        return metadata_.cb_disk_original();
    }
    const google::protobuf::RepeatedPtrField<FileMapping>& files() const {
        return payload_.mappings();
    }

  private:
    ContentManifestPayload payload_;
    ContentManifestMetadata metadata_;
};

} // namespace fumarole::content
