// What counts as a chunk from a nearby copy of a game, against a small server standing in for one.
#include "content/nearby_source.h"
#include "crypto/sha1.h"

#include <lucent/http.h>

#include <atomic>
#include <cstdio>
#include <string>

namespace fumarole::content {

namespace {

int failed = 0;

void expect(bool met, const char* what) {
    if (!met) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failed;
    }
}

ChunkData chunk_of(const std::string& bytes) {
    ChunkData chunk;
    chunk.set_sha(crypto::sha1(bytes));
    chunk.set_cb_original(static_cast<std::uint32_t>(bytes.size()));
    return chunk;
}

int run() {
    const std::string held = "0123456789abcdef";
    std::atomic<int> asked{0};
    std::atomic<bool> broken{false};
    lucent::http::Server server({}, [&](const lucent::http::Request& request) {
        ++asked;
        if (broken) {
            return lucent::http::Response::text(502, "Bad Gateway", "");
        }
        if (request.path() != "/key/Data%20Files/a.pak") {
            return lucent::http::Response::text(404, "Not Found", "");
        }
        if (request.header("Range") != "bytes=4-9") {
            return lucent::http::Response::text(416, "Range Not Satisfiable", "");
        }
        return lucent::http::Response::binary(206, "Partial Content", "application/octet-stream",
                                              held.substr(4, 6));
    });
    if (!server.start()) {
        std::fprintf(stderr, "FAILED: the server does not start\n");
        return 1;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(server.port()) + "/key";
    net::HttpClient http;

    NearbySource source(base);
    const auto got = source.chunk(http, "Data Files\\a.pak", 4, chunk_of("456789"));
    expect(got && std::string(got->begin(), got->end()) == "456789",
           "the bytes of a file there, at the chunk's place, are the chunk");
    expect(!source.chunk(http, "Data Files\\a.pak", 4, chunk_of("45678X")),
           "bytes with another SHA-1 are left to Steam");
    expect(!source.chunk(http, "other.pak", 0, chunk_of("0123")),
           "a file that is not there is left to Steam");

    for (int i = 0; i < 10; ++i) {
        expect(!source.chunk(http, "other.pak", 0, chunk_of("0123")), "it stays left to Steam");
    }
    expect(asked == 6, "a file that lacks chunk after chunk is not asked for again");

    broken = true;
    asked = 0;
    for (int i = 0; i < 10; ++i) {
        expect(!source.chunk(http, "b" + std::to_string(i), 0, chunk_of("0123")),
               "a copy that fails gives nothing");
    }
    expect(asked == 5, "a copy that keeps failing is given up");

    asked = 0;
    NearbySource none{""};
    expect(!none.chunk(http, "a", 0, chunk_of("0123")) && asked == 0,
           "without a copy nothing is asked");
    if (failed == 0) {
        std::puts("nearby_source: ok");
    }
    return failed == 0 ? 0 : 1;
}

} // namespace

} // namespace fumarole::content

int main() {
    return fumarole::content::run();
}
