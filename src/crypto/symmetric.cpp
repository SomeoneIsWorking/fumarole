#include "crypto/symmetric.h"

#include <mbedtls/aes.h>

#include <array>
#include <stdexcept>

namespace fumarole::crypto {

namespace {

constexpr std::size_t kBlockSize = 16;
constexpr unsigned kKeyBits = kSymmetricKeySize * 8;

class Decryption {
  public:
    explicit Decryption(std::span<const std::uint8_t, kSymmetricKeySize> key) {
        mbedtls_aes_init(&aes_);
        if (mbedtls_aes_setkey_dec(&aes_, key.data(), kKeyBits) != 0) {
            mbedtls_aes_free(&aes_);
            throw std::runtime_error("the AES key was refused");
        }
    }
    ~Decryption() {
        mbedtls_aes_free(&aes_);
    }
    Decryption(const Decryption&) = delete;
    Decryption& operator=(const Decryption&) = delete;

    std::array<std::uint8_t, kBlockSize> block(std::span<const std::uint8_t> input) {
        std::array<std::uint8_t, kBlockSize> out{};
        check(mbedtls_aes_crypt_ecb(&aes_, MBEDTLS_AES_DECRYPT, input.data(), out.data()));
        return out;
    }
    std::vector<std::uint8_t> chain(std::span<const std::uint8_t> input,
                                    std::array<std::uint8_t, kBlockSize> iv) {
        std::vector<std::uint8_t> out(input.size());
        check(mbedtls_aes_crypt_cbc(&aes_, MBEDTLS_AES_DECRYPT, input.size(), iv.data(),
                                    input.data(), out.data()));
        return out;
    }

  private:
    static void check(int error) {
        if (error != 0) {
            throw std::runtime_error("AES decryption failed");
        }
    }

    mbedtls_aes_context aes_{};
};

void remove_padding(std::vector<std::uint8_t>& plain) {
    const std::size_t padding = plain.back();
    bool whole = padding >= 1 && padding <= kBlockSize;
    for (std::size_t i = 1; whole && i <= padding; ++i) {
        whole = plain[plain.size() - i] == padding;
    }
    if (!whole) {
        throw std::runtime_error("AES decryption failed (wrong key or corrupt data)");
    }
    plain.resize(plain.size() - padding);
}

} // namespace

std::vector<std::uint8_t> symmetric_decrypt(std::span<const std::uint8_t> data,
                                            std::span<const std::uint8_t, kSymmetricKeySize> key) {
    if (data.size() <= kSymmetricIvSize || (data.size() - kSymmetricIvSize) % kBlockSize != 0) {
        throw std::runtime_error("encrypted data is not an IV plus whole AES blocks");
    }
    Decryption aes(key);
    std::vector<std::uint8_t> plain =
        aes.chain(data.subspan(kSymmetricIvSize), aes.block(data.first(kSymmetricIvSize)));
    remove_padding(plain);
    return plain;
}

} // namespace fumarole::crypto
