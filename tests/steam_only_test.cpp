// Which marked games only Steam itself can start.
#include "launch/steam_only.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fputs("usage: steam_only_test <folder>\n", stderr);
        return 2;
    }
    namespace fs = std::filesystem;
    using fumarole::kv::parse_text;
    const fs::path game = argv[1];
    fs::remove_all(game);
    fs::create_directories(game);
    int failed = 0;
    const auto expect = [&failed](bool met, const char* what) {
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed;
        }
    };
    const auto write = [&game](const std::string& text) {
        std::ofstream(game / "Game.exe", std::ios::binary) << text;
    };
    const auto marked = parse_text(R"("config" { "checkguid" "game.exe" "cegpublickey" "30" })");
    const auto key_only = parse_text(R"("config" { "cegpublickey" "30" })");
    using fumarole::launch::needs_steam_itself;

    expect(!needs_steam_itself(marked, game), "a marked file that is not there");
    write("MZ no channel");
    expect(!needs_steam_itself(marked, game), "a later build without the check");
    write(std::string("MZ\0", 3) + "STEAM_DRM_IPC");
    expect(needs_steam_itself(marked, game), "a build that asks Steam, named in another case");
    expect(!needs_steam_itself(key_only, game), "a game that is not marked");
    return failed == 0 ? 0 : 1;
}
