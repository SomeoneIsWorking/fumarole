#include "crypto/symmetric.h"

#include <openssl/evp.h>

#include <memory>
#include <stdexcept>

namespace fumarole::crypto {

namespace {

struct CipherContextFree {
    void operator()(EVP_CIPHER_CTX* context) const {
        EVP_CIPHER_CTX_free(context);
    }
};

std::vector<std::uint8_t> aes_decrypt(const EVP_CIPHER* cipher, std::span<const std::uint8_t> input,
                                      std::span<const std::uint8_t, kSymmetricKeySize> key,
                                      const std::uint8_t* iv, bool padding) {
    std::unique_ptr<EVP_CIPHER_CTX, CipherContextFree> context(EVP_CIPHER_CTX_new());
    if (!context) {
        throw std::runtime_error("EVP_CIPHER_CTX_new failed");
    }
    std::vector<std::uint8_t> out(input.size() + EVP_MAX_BLOCK_LENGTH);
    int length = 0;
    int total = 0;
    bool ok = EVP_DecryptInit_ex(context.get(), cipher, nullptr, key.data(), iv) == 1 &&
              EVP_CIPHER_CTX_set_padding(context.get(), padding ? 1 : 0) == 1 &&
              EVP_DecryptUpdate(context.get(), out.data(), &length, input.data(),
                                static_cast<int>(input.size())) == 1;
    total = length;
    ok = ok && EVP_DecryptFinal_ex(context.get(), out.data() + total, &length) == 1;
    if (!ok) {
        throw std::runtime_error("AES decryption failed (wrong key or corrupt data)");
    }
    total += length;
    out.resize(static_cast<std::size_t>(total));
    return out;
}

} // namespace

std::vector<std::uint8_t> symmetric_decrypt(std::span<const std::uint8_t> data,
                                            std::span<const std::uint8_t, kSymmetricKeySize> key) {
    if (data.size() <= kSymmetricIvSize || (data.size() - kSymmetricIvSize) % 16 != 0) {
        throw std::runtime_error("encrypted data is not an IV plus whole AES blocks");
    }
    std::vector<std::uint8_t> iv =
        aes_decrypt(EVP_aes_256_ecb(), data.first(kSymmetricIvSize), key, nullptr, false);
    return aes_decrypt(EVP_aes_256_cbc(), data.subspan(kSymmetricIvSize), key, iv.data(), true);
}

} // namespace fumarole::crypto
