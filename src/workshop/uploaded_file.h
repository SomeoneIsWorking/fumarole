#pragma once

#include "net/http_client.h"

#include <cstdint>
#include <string>

namespace fumarole::workshop {

// A file uploaded to Steam (a single-file item, a preview, a leaderboard attachment) from the
// address Steam gave for it. `size` is Steam's size of it, 0 when Steam names none; throws when
// the server does not send exactly that.
std::string fetch_uploaded_file(net::HttpClient& http, const std::string& url, std::uint64_t size);

} // namespace fumarole::workshop
