#include "content/manifest.h"

#include <openssl/evp.h>

#include <cctype>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace fumarole::content {

namespace {

constexpr std::uint32_t kPayloadMagic = 0x71F617D0;
constexpr std::uint32_t kMetadataMagic = 0x1F4812BE;
constexpr std::uint32_t kSignatureMagic = 0x1B81B817;
constexpr std::uint32_t kEndMagic = 0x32C415AB;

std::uint32_t read_u32(std::span<const std::uint8_t> bytes, size_t offset) {
    if (offset + 4 > bytes.size()) {
        throw std::runtime_error("depot manifest truncated");
    }
    std::uint32_t value = 0;
    std::memcpy(&value, bytes.data() + offset, 4);
    return value;
}

void append_u32(std::string& out, std::uint32_t value) {
    char bytes[4];
    std::memcpy(bytes, &value, 4);
    out.append(bytes, 4);
}

void append_section(std::string& out, std::uint32_t magic, const std::string& body) {
    append_u32(out, magic);
    append_u32(out, static_cast<std::uint32_t>(body.size()));
    out += body;
}

// Encrypted names are base64 with a trailing newline; whitespace is not part of the data.
std::vector<std::uint8_t> base64_decode(std::string_view encoded) {
    std::string text;
    for (char c : encoded) {
        if (std::isspace(static_cast<unsigned char>(c)) == 0) {
            text.push_back(c);
        }
    }
    std::vector<std::uint8_t> out(text.size() / 4 * 3 + 3);
    int length = EVP_DecodeBlock(out.data(), reinterpret_cast<const unsigned char*>(text.data()),
                                 static_cast<int>(text.size()));
    if (length < 0 || text.size() % 4 != 0) {
        throw std::runtime_error("manifest name is not base64: " + text);
    }
    // EVP_DecodeBlock counts the bytes standing for '=' padding.
    size_t padding = 0;
    for (size_t i = text.size(); i > 0 && text[i - 1] == '='; --i) {
        ++padding;
    }
    out.resize(static_cast<size_t>(length) - padding);
    return out;
}

std::string decrypt_name(std::string_view encrypted,
                         std::span<const std::uint8_t, crypto::kSymmetricKeySize> key) {
    std::vector<std::uint8_t> plain = crypto::symmetric_decrypt(base64_decode(encrypted), key);
    std::string name(plain.begin(), plain.end());
    while (!name.empty() && name.back() == '\0') {
        name.pop_back();
    }
    return name;
}

} // namespace

Manifest Manifest::parse(std::span<const std::uint8_t> bytes) {
    Manifest manifest;
    bool have_payload = false;
    bool have_metadata = false;
    size_t offset = 0;
    while (true) {
        std::uint32_t magic = read_u32(bytes, offset);
        offset += 4;
        if (magic == kEndMagic) {
            break;
        }
        std::uint32_t size = read_u32(bytes, offset);
        offset += 4;
        if (offset + size > bytes.size()) {
            throw std::runtime_error("depot manifest section runs past the end");
        }
        const void* body = bytes.data() + offset;
        auto body_size = static_cast<int>(size);
        offset += size;
        if (magic == kPayloadMagic) {
            have_payload = manifest.payload_.ParseFromArray(body, body_size);
        } else if (magic == kMetadataMagic) {
            have_metadata = manifest.metadata_.ParseFromArray(body, body_size);
        } else if (magic != kSignatureMagic) {
            throw std::runtime_error("depot manifest has an unknown section " +
                                     std::to_string(magic));
        }
    }
    if (!have_payload || !have_metadata) {
        throw std::runtime_error("depot manifest lacks a valid payload or metadata section");
    }
    return manifest;
}

void Manifest::decrypt_names(std::span<const std::uint8_t, crypto::kSymmetricKeySize> depot_key) {
    if (!metadata_.filenames_encrypted()) {
        return;
    }
    for (FileMapping& file : *payload_.mutable_mappings()) {
        file.set_filename(decrypt_name(file.filename(), depot_key));
        if (!file.linktarget().empty()) {
            file.set_linktarget(decrypt_name(file.linktarget(), depot_key));
        }
    }
    metadata_.set_filenames_encrypted(false);
}

std::string Manifest::serialize() const {
    std::string out;
    append_section(out, kPayloadMagic, payload_.SerializeAsString());
    append_section(out, kMetadataMagic, metadata_.SerializeAsString());
    append_u32(out, kEndMagic);
    return out;
}

std::filesystem::path Manifest::relative_path(std::string_view name) {
    std::filesystem::path path;
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = name.find_first_of("\\/", start);
        if (end == std::string_view::npos) {
            end = name.size();
        }
        std::string_view part = name.substr(start, end - start);
        if (part == "..") {
            throw std::runtime_error("manifest name leaves the install directory: " +
                                     std::string(name));
        }
        if (!part.empty() && part != ".") {
            path /= std::string(part);
        } else if (part.empty() && start == 0 && end < name.size()) {
            throw std::runtime_error("manifest name is absolute: " + std::string(name));
        }
        start = end + 1;
    }
    if (path.empty()) {
        throw std::runtime_error("manifest name is empty");
    }
    return path;
}

} // namespace fumarole::content
