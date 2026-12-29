// Which programs start through the signed steamclient shell, on made-up program files.
// Usage: steamstub_shell_test <empty folder>
#include "launch/steamstub_shell.h"

#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

enum class Bits : std::uint16_t { k32 = 0x10b, k64 = 0x20b };

// A program of headers only, with one section named `section`.
void write_program(const std::filesystem::path& path, Bits bits, std::string_view section) {
    constexpr std::size_t kHeader = 0x40;
    constexpr std::size_t kOptionalSize = 0xf0;
    constexpr std::size_t kSection = kHeader + 24 + kOptionalSize;
    std::vector<char> bytes(kSection + 40);
    const auto put = [&bytes](std::size_t at, auto value) {
        std::memcpy(bytes.data() + at, &value, sizeof value);
    };
    put(0, std::uint16_t{0x5a4d});
    put(0x3c, static_cast<std::uint32_t>(kHeader));
    put(kHeader, std::uint32_t{0x00004550});
    put(kHeader + 6, std::uint16_t{1});
    put(kHeader + 20, static_cast<std::uint16_t>(kOptionalSize));
    put(kHeader + 24, static_cast<std::uint16_t>(bits));
    std::memcpy(bytes.data() + kSection, section.data(), section.size());
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary)
        .write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

int failures = 0;

void expect(bool wanted, const std::filesystem::path& program, const char* what) {
    if (fumarole::launch::needs_signed_steamclient(program) != wanted) {
        std::cerr << "FAIL: " << what << ": expected " << std::boolalpha << wanted << '\n';
        ++failures;
    }
}

} // namespace

int main(int argc, char** argv) try {
    if (argc != 2) {
        std::cerr << "usage: steamstub_shell_test <empty folder>\n";
        return 2;
    }
    const std::filesystem::path root = argv[1];
    std::filesystem::remove_all(root);

    write_program(root / "wrapped64/game.exe", Bits::k64, ".bind");
    expect(true, root / "wrapped64/game.exe", "a wrapped 64-bit game");

    write_program(root / "wrapped32/game.exe", Bits::k32, ".bind");
    expect(true, root / "wrapped32/game.exe", "a wrapped 32-bit game");

    write_program(root / "behind/Launcher.exe", Bits::k32, ".text");
    write_program(root / "behind/game.EXE", Bits::k32, ".bind");
    expect(true, root / "behind/Launcher.exe", "a launcher beside its wrapped game");

    write_program(root / "other/tool.exe", Bits::k32, ".text");
    write_program(root / "other/game.exe", Bits::k64, ".bind");
    expect(false, root / "other/tool.exe", "a program beside a wrapped one of the other bitness");

    write_program(root / "plain/game.exe", Bits::k64, ".text");
    write_program(root / "plain/data.bin", Bits::k64, ".bind");
    expect(false, root / "plain/game.exe", "a game with no wrapped program");

    std::filesystem::remove_all(root);
    return failures == 0 ? 0 : 1;
} catch (const std::exception& failure) {
    std::cerr << failure.what() << '\n';
    return 1;
}
