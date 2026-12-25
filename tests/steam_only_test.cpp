// Which files of a marked game Steam makes.
#include "launch/steam_only.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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
    using fumarole::launch::steam_made_files;
    using Names = std::vector<std::string>;

    expect(steam_made_files(marked, game).empty(), "a marked file that is not there");
    write("MZ no channel");
    expect(steam_made_files(marked, game).empty(), "a later build without the check");
    write(std::string("MZ\0", 3) + "STEAM_DRM_IPC");
    expect(steam_made_files(marked, game) == Names{"Game.exe"},
           "a build that asks Steam, named in another case");
    expect(steam_made_files(key_only, game).empty(), "a game that is not marked");
    fs::create_directories(game / "Binaries");
    std::ofstream(game / "Binaries" / "Two.exe", std::ios::binary) << "STEAM_DRM_IPC";
    expect(steam_made_files(parse_text(R"("config" { "checkguids" "two.exe;game.exe;gone.exe" })"),
                            game) == Names{"Binaries/Two.exe", "Game.exe"},
           "several marked files, one in a folder");
    return failed == 0 ? 0 : 1;
}
