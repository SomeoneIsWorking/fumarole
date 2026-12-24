#pragma once

#include <cstddef>
#include <string>

namespace fumarole::net {

// Inflates gzip data of a declared size; throws when it is anything else.
std::string gunzip(const std::string& data, std::size_t expected);

} // namespace fumarole::net
