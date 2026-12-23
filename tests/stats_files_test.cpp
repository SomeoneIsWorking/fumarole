// An app's stats on disk: the names Steam's client uses, the schema untouched, the values read
// back as binary KeyValues, and a folder that cannot be written costing nothing but the files.
#include "stats/stats_files.h"

#include "kv/key_values.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>

namespace {

constexpr std::uint64_t kAccount = 76561197960265728ULL + 42;

int expect(bool holds, const char* what) {
    if (!holds) {
        std::fprintf(stderr, "failed: %s\n", what);
    }
    return holds ? 0 : 1;
}

std::string content(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int run(const std::filesystem::path& dir) {
    std::filesystem::remove_all(dir);
    const fumarole::stats::StatsFiles files(dir, 480, kAccount);
    files.keep_schema("as sent");
    files.keep_values({{.id = 1, .value = 0x80000001U, .unlocks = {{0, 1700000000}, {31, 0}}},
                       {.id = 7, .value = 12, .unlocks = {}}});
    int failed = expect(content(dir / "stats" / "UserGameStatsSchema_480.bin") == "as sent",
                        "the schema is kept as sent");
    const std::string bytes = content(dir / "stats" / "UserGameStats_42_480.bin");
    const fumarole::kv::Node values = fumarole::kv::parse_binary(
        std::span(reinterpret_cast<const std::byte*>(bytes.data()), bytes.size()));
    failed += expect(values.text("cache/1/AchievementTimes/0") == "1700000000",
                     "an unlock keeps its time");
    failed += expect(values.path("cache/1/AchievementTimes/31") != nullptr,
                     "the last bit is an unlock too");
    failed += expect(values.text("cache/7/data") == "12", "a plain stat keeps its value");
    failed += expect(values.path("cache/7/AchievementTimes") == nullptr, "and has no unlocks");

    std::ofstream(dir / "file") << "in the way";
    fumarole::stats::StatsFiles(dir / "file", 480, kAccount).keep_schema("x");
    failed += expect(content(dir / "file") == "in the way", "a folder that cannot be made is left");
    return failed == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return argc == 2 ? run(argv[1]) : 2;
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "%s\n", failure.what());
        return 1;
    }
}
