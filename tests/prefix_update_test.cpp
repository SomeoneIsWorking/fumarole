// A prefix's setup by a stand-in for Wine, stopped and failing where the real one can be: it counts
// as made only when it is whole. And how a build without Mono is told from one with it.
#include "launch/dll_overrides.h"
#include "launch/prefix_update.h"
#include "launch/wine_build.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;
namespace launch = fumarole::launch;

// Like wineboot it notes the update first, does nothing when that is noted already, and stops
// before the step STOP names.
constexpr const char* kFakeWine = R"(#!/bin/sh
echo "$WINEDLLOVERRIDES" >> "$SEEN"
[ -e "$WINEPREFIX/.update-timestamp" ] && exit 0
step() { if [ "$STOP" = "$1" ]; then kill -9 $$; fi; }
step stamp
echo 100 > "$WINEPREFIX/.update-timestamp"
step registry
printf 'WINE REGISTRY\n#arch=win64\n' > "$WINEPREFIX/system.reg"
[ -e "$WINEPREFIX/user.reg" ] || echo new > "$WINEPREFIX/user.reg"
step system32
mkdir -p "$WINEPREFIX/drive_c/windows/system32" "$WINEPREFIX/drive_c/windows/syswow64"
echo k > "$WINEPREFIX/drive_c/windows/system32/kernel32.dll"
step syswow64
[ "$STOP" = quietly ] && exit 0
echo k > "$WINEPREFIX/drive_c/windows/syswow64/kernel32.dll"
step last
echo all > "$WINEPREFIX/finished"
)";

int failures = 0;

void expect(bool holds, const std::string& what) {
    if (!holds) {
        std::fprintf(stderr, "FAILED: %s\n", what.c_str());
        ++failures;
    }
}

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string wide(const std::string& text) {
    std::string out;
    for (const char letter : text) {
        out += letter;
        out += '\0';
    }
    return out + std::string(2, '\0');
}

struct Machine {
    explicit Machine(const fs::path& folder) : root(folder) {
        fs::remove_all(root);
        write(wine(), kFakeWine);
        write(root / "build" / "bin" / "wineserver", "#!/bin/sh\n");
        for (const char* name : {"wine", "wineserver"}) {
            fs::permissions(root / "build" / "bin" / name, fs::perms::owner_all);
        }
        write(root / "build" / "lib" / "wine" / "i386-windows" / "kernel32.dll", "k");
        write(root / "build" / "lib" / "wine" / "x86_64-windows" / "mscoree.dll",
              "MZ" + wide("\\\\?\\unix" + (root / "named" / "mono").string()) +
                  wide("\\wine-mono-11.3.0"));
        fs::create_directories(prefix());
    }
    fs::path wine() const {
        return root / "build" / "bin" / "wine";
    }
    fs::path prefix() const {
        return root / "prefix";
    }
    fs::path cache() const {
        return root / "cache";
    }
    launch::WineCommand command(const std::string& stop) const {
        launch::WineCommand command;
        command.wine = wine();
        command.prefix = prefix();
        command.environment = {{"WINEPREFIX", prefix().string()},
                               {launch::kDllOverridesVariable, "mshtml="},
                               {"SEEN", (root / "seen").string()},
                               {"STOP", stop}};
        return command;
    }
    // Whether the setup went through.
    bool update(const std::string& stop) const {
        try {
            launch::update_prefix(command(stop), false, cache());
        } catch (const std::runtime_error&) {
            return false;
        }
        return true;
    }
    fs::path root;
};

void check_stops(const fs::path& root) {
    for (const char* stop : {"stamp", "registry", "system32", "syswow64", "last", "quietly"}) {
        const Machine machine(root / stop);
        const fs::path save = machine.prefix() / "drive_c" / "users" / "me" / "a.sav";
        write(save, "progress");
        const std::string at = std::string(" (stopped before ") + stop + ")";
        expect(!launch::is_half_made(machine.command("")),
               "a prefix nothing began is not one" + at);
        expect(!machine.update(stop), "a stopped setup is told" + at);
        expect(launch::is_half_made(machine.command("")), "and remembered" + at);
        launch::WineCommand wrapped = machine.command("");
        wrapped.wrapper = "/bin/true";
        expect(launch::is_half_made(wrapped), "whatever starts next" + at);
        write(machine.prefix() / "user.reg", "the player's");
        expect(machine.update("") && read(machine.prefix() / "finished") == "all\n",
               "the next start completes it" + at);
        expect(!launch::is_half_made(machine.command("")), "and it is whole" + at);
        expect(read(save) == "progress" && read(machine.prefix() / "user.reg") == "the player's",
               "with all the player had" + at);
    }
}

// A prefix no marker tells of, as an earlier fumarole left it.
void check_left_before(const fs::path& root) {
    const Machine machine(root);
    expect(machine.update(""), "a new prefix");
    fs::remove(machine.prefix() / "drive_c" / "windows" / "syswow64" / "kernel32.dll");
    expect(launch::is_half_made(machine.command("")), "an empty syswow64 is seen");
    launch::WineCommand wrapped = machine.command("");
    wrapped.wrapper = "/bin/true";
    expect(!launch::is_half_made(wrapped), "Proton's script completes its own copy");
    write(machine.prefix() / ".update-timestamp", "disable\n");
    expect(machine.update("") && !launch::is_half_made(machine.command("")), "and filled");
    expect(read(machine.prefix() / ".update-timestamp") == "disable\n",
           "updates the player turned off stay off");
    write(machine.prefix() / "system.reg", "WINE REGISTRY\n#arch=win32\n");
    fs::remove_all(machine.prefix() / "drive_c" / "windows" / "syswow64");
    expect(!launch::is_half_made(machine.command("")), "a 32-bit prefix has none");
}

void check_mono(const fs::path& root) {
    const Machine machine(root);
    const auto finds = [&machine] {
        return launch::finds_mono(machine.wine(), machine.cache());
    };
    expect(!finds(), "a build without Mono");
    expect(machine.update("") && read(root / "seen") == "mshtml=;mscoree=\n",
           "is not asked to install it");
    const fs::path own = root / "build" / "share" / "wine" / "mono";
    write(own / "wine-mono-10.0.0" / "bin" / "mono.dll", "m");
    expect(!finds(), "another version is none");
    for (const fs::path& place :
         {own / "wine-mono-11.3.0" / "bin", root / "named" / "mono" / "wine-mono-11.3.0"}) {
        write(place / "mono.dll", "m");
        expect(finds(), "found in " + place.string());
        fs::remove_all(place.filename() == "bin" ? place.parent_path() : place);
    }
    write(machine.cache() / "wine-mono-11.3.0-x86.msi", "m");
    expect(finds(), "found among Wine's downloads");
    fs::remove(root / "seen");
    fs::remove(machine.prefix() / ".update-timestamp");
    expect(machine.update("") && read(root / "seen") == "mshtml=\n", "and is installed");
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fputs("usage: prefix_update_test <folder>\n", stderr);
        return 2;
    }
    const fs::path root = fs::absolute(argv[1]);
    check_stops(root / "stops");
    check_left_before(root / "left");
    check_mono(root / "mono");
    return failures == 0 ? 0 : 1;
}
