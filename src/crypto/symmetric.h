#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace fumarole::crypto {

inline constexpr std::size_t kSymmetricKeySize = 32;
inline constexpr std::size_t kSymmetricIvSize = 16;

// Steam's symmetric scheme (SteamKit CryptoHelper.SymmetricDecrypt): the first 16 bytes are the IV
// under AES-256-ECB without padding, the rest is the plaintext under AES-256-CBC with PKCS7. Throws
// when the input is malformed or the padding does not check out.
std::vector<std::uint8_t> symmetric_decrypt(std::span<const std::uint8_t> data,
                                            std::span<const std::uint8_t, kSymmetricKeySize> key);

} // namespace fumarole::crypto
