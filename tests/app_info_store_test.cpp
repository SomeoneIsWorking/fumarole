// App info by its checksum: from a small server standing in for Steam's web host, then kept.
#include "account/app_info_store.h"
#include "crypto/hex.h"
#include "crypto/sha1.h"

#include <lucent/http.h>

#include <zlib.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::account {

namespace {

int failed = 0;

void expect(bool met, const char* what) {
    if (!met) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failed;
    }
}

std::string gzip(const std::string& text) {
    z_stream stream{};
    deflateInit2(&stream, Z_BEST_SPEED, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::string out(deflateBound(&stream, text.size()) + 32, '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
    stream.avail_in = static_cast<uInt>(text.size());
    stream.next_out = reinterpret_cast<Bytef*>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    deflate(&stream, Z_FINISH);
    out.resize(stream.total_out);
    deflateEnd(&stream);
    return out;
}

int run(const std::filesystem::path& dir) {
    std::filesystem::remove_all(dir);
    const std::string body = "\"appinfo\"\n{\n\t\"appid\"\t\t\"3620\"\n}\n";
    const std::string text = body + '\0';
    const AppInfoVersion game{3620, crypto::sha1(body), static_cast<std::uint32_t>(text.size())};
    AppInfoVersion wrong = game;
    wrong.app_id = 7;
    AppInfoVersion missing = game;
    missing.app_id = 8;
    std::atomic<int> asked{0};
    lucent::http::Server server({}, [&](const lucent::http::Request& request) {
        ++asked;
        const std::string name = "/sha/" + crypto::to_hex(game.sha) + ".txt.gz";
        if (request.path() == "/appinfo/3620" + name) {
            return lucent::http::Response::text(200, "OK", gzip(text));
        }
        if (request.path() == "/appinfo/7" + name) {
            return lucent::http::Response::text(200, "OK", gzip(std::string(text.size(), 'x')));
        }
        if (request.path() == "/appinfo/9" + name) {
            return lucent::http::Response::text(503, "Service Unavailable", "");
        }
        return lucent::http::Response::text(404, "Not Found", "");
    });
    if (!server.start()) {
        std::fprintf(stderr, "FAILED: the server does not start\n");
        return 1;
    }
    const AppInfoStore store(dir, "http://127.0.0.1:" + std::to_string(server.port()));

    expect(!store.kept(game), "an app never seen is not kept");
    const auto fetched = store.fetch(std::vector{game, wrong, missing});
    expect(fetched.size() == 1 && fetched.contains(3620) && fetched.at(3620) == text,
           "only the text with its checksum comes from the host");
    expect(store.kept(game) == text, "a fetched text is kept");
    expect(!store.kept(wrong), "a wrong text is not kept");
    expect(asked == 3, "a kept text is not asked for again");
    AppInfoVersion newer = game;
    newer.sha = crypto::sha1("newer");
    expect(!store.kept(newer), "a kept text is not a newer version's");
    store.keep(newer, text);
    expect(store.kept(game) == text, "a text that is not its version's replaces nothing");

    AppInfoVersion refused = game;
    refused.app_id = 9;
    bool threw = false;
    try {
        store.fetch(std::vector{game, refused});
    } catch (const std::runtime_error&) {
        threw = true;
    }
    expect(threw, "a host that cannot answer is an error, not a shorter list");
    return failed == 0 ? 0 : 1;
}

} // namespace

} // namespace fumarole::account

int main(int, char** argv) {
    return fumarole::account::run(argv[1]);
}
