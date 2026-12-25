// The programs Steam makes: Valve's files checked, a program made through a stand-in for Wine, when
// it still fits, and the folder the game starts from.
#include "launch/made_programs.h"
#include "launch/program_maker.h"
#include "launch/program_not_made.h"
#include "launch/valve_client.h"

#include <lucent/content.h>
#include <zlib.h>

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace account = fumarole::account;
namespace content = fumarole::content;
namespace launch = fumarole::launch;

int failed = 0;

void expect(bool met, const char* what) {
    if (!met) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failed;
    }
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

template <class Number> void put(std::string& bytes, std::size_t at, Number number) {
    std::memcpy(bytes.data() + at, &number, sizeof number);
}

// A PE file with one section and one raw data resource, STEAM_MINSTANCE, of 16 bytes `owner`.
std::string program(char owner) {
    constexpr std::size_t kPe = 0x40;
    constexpr std::size_t kSection = 0x200;
    constexpr std::uint32_t kAddress = 0x1000;
    std::string bytes(0x400, '\0');
    put<std::uint32_t>(bytes, 0x3c, kPe);
    put<std::uint32_t>(bytes, kPe, 0x4550);
    put<std::uint16_t>(bytes, kPe + 6, 1);
    put<std::uint16_t>(bytes, kPe + 20, 0xe0);
    put<std::uint16_t>(bytes, kPe + 24, 0x10b);
    put<std::uint32_t>(bytes, kPe + 24 + 96 + 16, kAddress);
    const std::size_t header = kPe + 24 + 0xe0;
    put<std::uint32_t>(bytes, header + 12, kAddress);
    put<std::uint32_t>(bytes, header + 16, 0x200);
    put<std::uint32_t>(bytes, header + 20, kSection);
    // Type 10, the name, the language, then the data's place.
    const auto directory = [&](std::size_t at, bool named, std::uint32_t name, std::uint32_t to) {
        put<std::uint16_t>(bytes, kSection + at + (named ? 12 : 14), 1);
        put<std::uint32_t>(bytes, kSection + at + 16, name);
        put<std::uint32_t>(bytes, kSection + at + 20, to);
    };
    directory(0, false, 10, 0x80000020);
    directory(0x20, true, 0x80000080, 0x80000040);
    directory(0x40, false, 1033, 0x60);
    put<std::uint32_t>(bytes, kSection + 0x60, kAddress + 0x100);
    put<std::uint32_t>(bytes, kSection + 0x64, 16);
    const std::string name = "STEAM_MINSTANCE";
    put<std::uint16_t>(bytes, kSection + 0x80, static_cast<std::uint16_t>(name.size()));
    for (std::size_t i = 0; i < name.size(); ++i) {
        bytes[kSection + 0x82 + (2 * i)] = name[i];
    }
    bytes.replace(kSection + 0x100, 16, 16, owner);
    return bytes;
}

std::string deflated(const std::string& text) {
    std::string out(text.size() + 64, '\0');
    z_stream stream{};
    deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
    stream.avail_in = static_cast<uInt>(text.size());
    stream.next_out = reinterpret_cast<Bytef*>(out.data());
    stream.avail_out = static_cast<uInt>(out.size());
    deflate(&stream, Z_FINISH);
    out.resize(stream.total_out);
    deflateEnd(&stream);
    return out;
}

void check_valve_client(const fs::path& root) {
    const std::string text = "Valve's library";
    const std::string digest = lucent::content::sha256_hex(
        lucent::content::sha256(std::as_bytes(std::span(text.data(), text.size()))));
    std::string served = "....." + deflated(text);
    const std::array<launch::ValveFile, 1> files = {
        {{"bin/a.dll", 5, served.size() - 5, text.size(), digest.c_str()}}};
    int fetches = 0;
    const launch::ValveClient client(root, files, [&](std::uint64_t offset, std::uint64_t size) {
        ++fetches;
        return served.substr(offset, size);
    });
    const auto quiet = [](std::uint64_t, std::uint64_t) {
    };
    expect(client.missing_bytes() == served.size() - 5, "a missing file counts");
    client.fetch(quiet);
    client.fetch(quiet);
    expect(read(root / "bin" / "a.dll") == text && fetches == 1, "fetched once");
    write(root / "bin" / "a.dll", "Valve's librarx");
    expect(client.missing_bytes() != 0, "a changed file is fetched again");
    write(root / "bin" / "junk", "x");
    client.fetch(quiet);
    const fs::path steam = root.parent_path() / "steam";
    client.copy_to(steam);
    expect(read(steam / "bin" / "a.dll") == text && !fs::exists(steam / "bin" / "junk"),
           "Steam's folder gets Valve's files alone");
    served = "....." + deflated("Another library");
    write(root / "bin" / "a.dll", "");
    bool refused = false;
    try {
        client.fetch(quiet);
    } catch (const std::runtime_error&) {
        refused = true;
    }
    expect(refused && read(root / "bin" / "a.dll").empty(), "other bytes are refused");
}

content::InstallRecord game(const fs::path& install, std::uint64_t manifest) {
    content::InstallRecord record;
    record.app_id = 7;
    record.name = "Game";
    record.path = install;
    record.build_id = "1";
    record.depots = {{.depot_id = 71, .manifest_id = manifest, .size = 3}};
    return record;
}

// Stands in for Wine: checks what it is given as fumarole-make-program does and "makes" the
// program from $MADE, or refuses.
constexpr const char* kFakeWine = R"(#!/bin/sh
read -r nothing
client=$(printf '%s' "$2" | tr '\\' '/')
client="$WINEPREFIX/drive_c/${client#C:/}"
account=$(cat "$client/sign-in")
{ stat -c %a "$client/sign-in" || stat -f %Lp "$client/sign-in"; } > "$SEEN.mode" 2> /dev/null
printf '%s\n' "$*" > "$SEEN"
printf '%s\n' "$account" >> "$SEEN"
cat "$client/steamapps/appmanifest_7.acf" >> "$SEEN"
mkdir -p "$client/config" "$client/userdata/1"
echo "$account" > "$client/config/config.vdf"
echo "noise of the library"
echo "fumarole-make-program: making"
if [ "$MADE" = hang ]; then
    cat
    echo ended > "$SEEN.ended"
    exit 1
fi
if [ -z "$MADE" ]; then
    echo "fumarole-make-program: failed Steam said no"
    exit 1
fi
cat "$MADE" > "$client/steamapps/common/My Game/bin/Game.exe"
)";

bool holds_no_file(const fs::path& folder) {
    const fs::recursive_directory_iterator all(folder);
    return std::none_of(begin(all), end(all), [](const fs::directory_entry& entry) {
        return !entry.is_directory();
    });
}

void check_making(const fs::path& root) {
    const fs::path install = root / "library" / "My Game";
    const fs::path prefix = root / "prefix";
    const std::string foreign = program('s');
    write(install / "bin" / "Game.exe", foreign);
    write(install / "bin" / "Game.exe.304.STEAMSTART", "x");
    write(install / "bin" / "Game.dxvk-cache", "x");
    write(install / "bin" / "engine.dll", "e");
    write(install / "data" / "level", "l");
    fs::create_directories(prefix / "drive_c" / "windows");
    write(root / "made.exe", program('m'));
    write(root / "wine" / "wine", kFakeWine);
    write(root / "wine" / "wineserver", "#!/bin/sh\n");
    for (const char* name : {"wine", "wineserver"}) {
        fs::permissions(root / "wine" / name, fs::perms::owner_all);
    }

    const std::vector<std::string> names{"bin/Game.exe"};
    const content::InstallRecord record = game(install, 1);
    launch::MadePrograms programs(root / "data", record, names);
    expect(!programs.has_sources() && !programs.fit(prefix), "nothing is made at first");
    write(programs.depot_dir() / "bin" / "Game.exe", program('\0'));
    programs.took_sources({{"bin/Game.exe", 71, 1}});
    expect(programs.has_sources() && !programs.fit(prefix), "the depot's program is no made one");

    content::InstallRecord other_record = record;
    other_record.app_id = 8;
    launch::MadePrograms other(root / "data", other_record, names);
    write(other.depot_dir() / "bin" / "Game.exe", program('\0'));
    other.took_sources({{"bin/Game.exe", 71, 1}});

    launch::WineCommand ready;
    ready.wine = root / "wine" / "wine";
    ready.prefix = prefix;
    ready.environment = {
        {"WINEPREFIX", prefix.string()}, {"SEEN", (root / "seen").string()}, {"MADE", ""}};
    const account::StoredAccount account{"player", 76561198000000001, "secret-token"};
    const launch::ValveClient client(root / "client", {}, {});
    const launch::ProgramMaker maker(client, root / "logs" / "7-program.log");
    std::string steps;
    const auto on_step = [&steps](const std::string& step) {
        steps += step + ";";
    };
    std::string reason;
    try {
        maker.make(programs, record, ready, account, on_step);
    } catch (const launch::ProgramNotMade& failure) {
        reason = failure.what();
    }
    expect(reason == "Steam said no" && !programs.fit(prefix), "a refusal is told");
    const fs::path steam = prefix / "drive_c" / "fumarole" / "steam";
    expect(holds_no_file(steam), "a failed making leaves no file of Steam's");

    // A caller killed in the middle: its program ends by itself, and the folder it left is no harm.
    ready.environment.back().second = "hang";
    const pid_t caller = fork();
    if (caller == 0) {
        maker.make(programs, record, ready, account, [](const std::string&) {
            kill(getpid(), SIGKILL);
        });
        _exit(0);
    }
    int ended = 0;
    waitpid(caller, &ended, 0);
    expect(WIFSIGNALED(ended) && fs::exists(steam), "a killed making leaves its folder");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!fs::exists(root / "seen.ended") && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    expect(fs::exists(root / "seen.ended"), "the program ends with its caller");
    write(steam / "steamapps" / "leftover", "x");

    ready.environment.back().second = (root / "made.exe").string();
    maker.make(programs, record, ready, account, on_step);
    expect(steps == "making;making;", "the steps are passed on");
    expect(programs.fit(prefix), "a made program fits its prefix");
    const std::string seen = read(root / "seen");
    expect(seen.find("C:\\fumarole\\fumarole-make-program.exe C:\\fumarole\\steam 7\n") == 0 &&
               seen.substr(0, seen.find('\n')).find("secret") == std::string::npos &&
               seen.find("\"refresh_token\":\"secret-token\"") != std::string::npos,
           "the account goes through its file alone");
    expect(read(root / "seen.mode") == "600\n", "the account's file is the player's own");
    expect(seen.find("\"checkguid\"") != std::string::npos &&
               seen.find("Game.exe") != std::string::npos &&
               seen.find("\"installdir\"\t\t\"My Game\"") != std::string::npos,
           "Steam's manifest names the program");
    expect(read(root / "logs" / "7-program.log").find("secret") == std::string::npos,
           "the log holds no secret");
    expect(holds_no_file(steam) && fs::is_directory(steam / "config") &&
               fs::is_empty(steam / "userdata"),
           "only the folders the program checks stay");

    write(steam / "leftover", "x");
    write(steam / "config" / "leftover", "x");
    launch::ProgramMaker::clear(prefix);
    expect(holds_no_file(steam) && programs.fit(prefix),
           "a later launch empties a killed making's folder and the program still fits");
    maker.make(other, other_record, ready, account, on_step);
    expect(programs.fit(prefix), "another game's making keeps the folders this one checks");

    const fs::path folder = programs.game_folder();
    expect(folder.filename() == "My Game" && read(folder / "bin" / "Game.exe") == program('m') &&
               fs::is_symlink(folder / "bin" / "engine.dll") &&
               read(folder / "data" / "level") == "l" &&
               !fs::exists(folder / "bin" / "Game.exe.304.STEAMSTART") &&
               !fs::exists(folder / "bin" / "Game.dxvk-cache"),
           "the game's folder has the made program and links to the rest");
    expect(read(install / "bin" / "Game.exe") == foreign, "the install keeps its own");
    write(folder / "settings.ini", "mine");
    write(install / "new.pak", "n");
    fs::remove(install / "bin" / "engine.dll");
    programs.game_folder();
    expect(read(folder / "settings.ini") == "mine" && read(folder / "new.pak") == "n" &&
               !fs::is_symlink(folder / "bin" / "engine.dll"),
           "the links follow the install and the game's own files stay");

    expect(launch::MadePrograms(root / "data", record, names).fit(prefix), "it is found again");
    const launch::MadePrograms updated(root / "data", game(install, 2), names);
    expect(!updated.fit(prefix) && !updated.has_sources(), "an update needs a new one");
    fs::rename(prefix / "drive_c" / "windows", prefix / "drive_c" / "old");
    fs::create_directories(prefix / "drive_c" / "windows");
    expect(!programs.fit(prefix) && programs.has_sources(), "so does another Windows folder");
    fs::remove(prefix / "drive_c" / "windows");
    fs::rename(prefix / "drive_c" / "old", prefix / "drive_c" / "windows");
    expect(programs.fit(prefix), "the same folders fit again");
    fs::rename(steam / "config", steam / "old");
    fs::create_directories(steam / "config");
    expect(!programs.fit(prefix), "a Steam folder made anew does not");
    const fs::path store = root / "data" / "made-programs" / "7" / "programs.vdf";
    const std::string kept = read(store);
    write(store, kept.substr(0, kept.find("\"folders\"")) + "}\n");
    expect(launch::MadePrograms(root / "data", record, names).has_sources() &&
               !launch::MadePrograms(root / "data", record, names).fit(prefix),
           "nor does a program whose folders were not noted");
    write(store, kept);
    fs::remove(steam / "config");
    fs::rename(steam / "old", steam / "config");
    write(folder / "bin" / "Game.exe", program('x'));
    expect(!programs.fit(prefix), "and a changed program");
    launch::MadePrograms::forget(root / "data", 7);
    expect(read(install / "data" / "level") == "l", "forgetting leaves the install");
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const fs::path root = fs::absolute(argv[1]);
    fs::remove_all(root);
    write(root / "blank.exe", program('\0'));
    write(root / "someones.exe", program('s'));
    expect(!launch::is_steam_made(root / "blank.exe") &&
               launch::is_steam_made(root / "someones.exe"),
           "a made program is told from the depot's");
    check_valve_client(root / "valve");
    check_making(root / "making");
    return failed == 0 ? 0 : 1;
}
