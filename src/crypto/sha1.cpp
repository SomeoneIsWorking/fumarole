#include "crypto/sha1.h"

#include <openssl/evp.h>

#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace fumarole::crypto {

namespace {

constexpr std::string_view kHexDigits = "0123456789abcdef";
constexpr std::size_t kReadBuffer = std::size_t{1} << 20U;

struct DigestFree {
    void operator()(EVP_MD_CTX* context) const {
        EVP_MD_CTX_free(context);
    }
};

class Sha1 {
  public:
    Sha1() : context_(EVP_MD_CTX_new()) {
        if (!context_ || EVP_DigestInit_ex(context_.get(), EVP_sha1(), nullptr) != 1) {
            throw std::runtime_error("SHA-1 is unavailable");
        }
    }
    void update(const char* data, std::size_t size) {
        if (EVP_DigestUpdate(context_.get(), data, size) != 1) {
            throw std::runtime_error("SHA-1 update failed");
        }
    }
    std::string finish() {
        std::string digest(kSha1Size, '\0');
        unsigned length = 0;
        if (EVP_DigestFinal_ex(context_.get(), reinterpret_cast<unsigned char*>(digest.data()),
                               &length) != 1 ||
            length != kSha1Size) {
            throw std::runtime_error("SHA-1 final failed");
        }
        return digest;
    }

  private:
    std::unique_ptr<EVP_MD_CTX, DigestFree> context_;
};

} // namespace

std::string sha1(std::string_view bytes) {
    Sha1 digest;
    digest.update(bytes.data(), bytes.size());
    return digest.finish();
}

std::string sha1_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read " + path.string());
    }
    Sha1 digest;
    std::vector<char> buffer(kReadBuffer);
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        if (in.gcount() > 0) {
            digest.update(buffer.data(), static_cast<std::size_t>(in.gcount()));
        }
    }
    if (!in.eof()) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return digest.finish();
}

std::string to_hex(std::string_view digest) {
    std::string hex;
    hex.reserve(digest.size() * 2);
    for (char c : digest) {
        auto byte = static_cast<unsigned char>(c);
        hex.push_back(kHexDigits[byte >> 4U]);
        hex.push_back(kHexDigits[byte & 0xFU]);
    }
    return hex;
}

} // namespace fumarole::crypto
