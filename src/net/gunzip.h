#pragma once

#include <cstddef>
#include <string>

namespace fumarole::net {

// Inflates gzip data of a declared size; throws when it is anything else.
std::string gunzip(const std::string& data, std::size_t expected);
// The same for bare deflate data, as a ZIP entry holds it.
std::string inflate_raw(const std::string& data, std::size_t expected);

} // namespace fumarole::net
