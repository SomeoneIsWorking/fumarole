#include "crypto/sha1.h"

#include <mbedtls/sha1.h>

#include <fstream>
#include <stdexcept>
#include <vector>

namespace fumarole::crypto {

namespace {

constexpr std::size_t kReadBuffer = std::size_t{1} << 20U;

const unsigned char* as_bytes(const char* data) {
    return reinterpret_cast<const unsigned char*>(data);
}

class Sha1 {
  public:
    Sha1() {
        mbedtls_sha1_init(&context_);
        if (mbedtls_sha1_starts(&context_) != 0) {
            throw std::runtime_error("SHA-1 is unavailable");
        }
    }
    ~Sha1() {
        mbedtls_sha1_free(&context_);
    }
    Sha1(const Sha1&) = delete;
    Sha1& operator=(const Sha1&) = delete;

    void update(const char* data, std::size_t size) {
        if (mbedtls_sha1_update(&context_, as_bytes(data), size) != 0) {
            throw std::runtime_error("SHA-1 update failed");
        }
    }
    std::string finish() {
        std::string digest(kSha1Size, '\0');
        if (mbedtls_sha1_finish(&context_, reinterpret_cast<unsigned char*>(digest.data())) != 0) {
            throw std::runtime_error("SHA-1 final failed");
        }
        return digest;
    }

  private:
    mbedtls_sha1_context context_{};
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

} // namespace fumarole::crypto
