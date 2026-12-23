#pragma once

#include <string>
#include <string_view>

namespace fumarole::crypto {

// Lower-case hex of a digest, as Steam names chunks and fumarole records hashes.
std::string to_hex(std::string_view digest);

} // namespace fumarole::crypto
