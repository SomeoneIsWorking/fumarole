#include "net/gunzip.h"

#include <zlib.h>

#include <stdexcept>

namespace fumarole::net {

namespace {

// zlib's `window_bits` for a gzip wrapper, and for none.
constexpr int kGzipWindow = 16 + MAX_WBITS;
constexpr int kRawWindow = -MAX_WBITS;

std::string inflate_all(const std::string& data, std::size_t expected, int window_bits) {
    std::string out(expected, '\0');
    z_stream stream{};
    if (inflateInit2(&stream, window_bits) != Z_OK) {
        throw std::runtime_error("inflateInit2 failed");
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    stream.avail_in = static_cast<uInt>(data.size());
    stream.next_out = reinterpret_cast<Bytef*>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    int rc = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (rc != Z_STREAM_END || stream.total_out != expected) {
        throw std::runtime_error("compressed data did not inflate to its declared size");
    }
    return out;
}

} // namespace

std::string gunzip(const std::string& data, std::size_t expected) {
    return inflate_all(data, expected, kGzipWindow);
}

std::string inflate_raw(const std::string& data, std::size_t expected) {
    return inflate_all(data, expected, kRawWindow);
}

} // namespace fumarole::net
