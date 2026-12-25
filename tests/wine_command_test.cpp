// The command a Windows game starts with: its DLL overrides and its Wine desktop.
#include "launch/dll_overrides.h"
#include "launch/wine_desktop.h"
#include "launch/wine_launch.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using fumarole::launch::WineCommand;
using fumarole::launch::WineLauncher;
using fumarole::launch::WineLaunchRequest;

int check(const char* what, const std::string& got, const std::string& wanted) {
    if (got == wanted) {
        return 0;
    }
    std::fprintf(stderr, "FAILED: %s: %s, wanted %s\n", what, got.c_str(), wanted.c_str());
    return 1;
}

void place(const fs::path& file) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << "x";
}

std::string joined(const std::vector<std::string>& words) {
    std::string all;
    for (const std::string& word : words) {
        all += (all.empty() ? "" : "|") + word;
    }
    return all;
}

std::string variable(const WineCommand& command, const std::string& name) {
    for (const auto& [key, value] : command.environment) {
        if (key == name) {
            return value;
        }
    }
    return "none";
}

// The command for a game in `root`, whose Wine has no wine.inf beside it, as Android's has none.
WineCommand prepared(const fs::path& root, const WineLaunchRequest& request) {
    fumarole::content::InstallRecord record;
    record.app_id = 7;
    record.path = root / "My Game";
    fumarole::launch::LaunchOption option;
    option.executable = "bin\\game.exe";
    option.arguments = R"(-name "a b")";
    return WineLauncher(fumarole::Config::from_environment()).prepare(record, option, request, {});
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const fs::path root = fs::absolute(argv[1]);
    fs::remove_all(root);
    const fs::path wine = root / "engine" / "arm64-v8a" / "bin" / "wine";
    place(wine);
    place(root / "engine" / "share" / "wine" / "wine.inf");
    place(root / "My Game" / "bin" / "game.exe");
    for (const char* name : {"fumarole-launch.exe", "fumarole-launch64.exe",
                             "fumarole-make-program.exe", "steamclient.dll", "steamclient64.dll"}) {
        place(root / "windows files" / name);
    }
    ::setenv("FUMAROLE_CONFIG_DIR", (root / "config").c_str(), 1);
    ::setenv("FUMAROLE_DATA_DIR", (root / "data").c_str(), 1);
    ::setenv("FUMAROLE_WINDOWS_DIR", (root / "windows files").c_str(), 1);
    ::setenv("WINEDLLOVERRIDES", "d3d11,dxgi=n,b;mscoree=", 1);

    using fumarole::launch::is_desktop_spec;
    using fumarole::launch::with_dll_overrides;
    int failed = 0;
    failed += check("overrides with none inherited", with_dll_overrides("", "mshtml="), "mshtml=");
    failed +=
        check("overrides after a closing separator", with_dll_overrides("a=n;", "b="), "a=n;b=");
    failed += check("a desktop with a driver",
                    std::to_string(is_desktop_spec("shell,2560x1600,android")), "1");
    for (const char* bad : {"", ",800x600", "a b", "a\"b"}) {
        failed += check("no desktop", std::to_string(is_desktop_spec(bad)), "0");
    }

    WineLaunchRequest request;
    request.wine = wine;
    request.extra_arguments = {"last"};
    std::string game = root.string() + "/My Game/bin/game.exe";
    for (char& c : game) {
        c = c == '/' ? '\\' : c;
    }
    const std::string launched = "C:\\fumarole\\fumarole-launch.exe|Z:" + game + "|-name|a b|last";
    const WineCommand plain = prepared(root, request);
    failed += check("a launch", joined(plain.arguments), launched);
    failed += check("the caller's overrides kept", variable(plain, "WINEDLLOVERRIDES"),
                    "d3d11,dxgi=n,b;mscoree=;mshtml=");
    failed += check("the Windows files staged from the folder named",
                    std::to_string(fs::is_regular_file(root / "data" / "prefix" / "drive_c" /
                                                       "fumarole" / "steam.dll")),
                    "1");

    failed += check("no start check answered for an app not owned",
                    variable(plain, "FUMAROLE_START_CHANNEL"), "none");
    request.owned = true;
    failed += check("the start check answered for an owned app",
                    variable(prepared(root, request), "FUMAROLE_START_CHANNEL"), "1");

    request.desktop = "shell,1280x800";
    const WineCommand desktop = prepared(root, request);
    failed += check("a launch in a desktop", joined(desktop.arguments),
                    "C:\\windows\\system32\\explorer.exe|/desktop=shell,1280x800|" + launched);
    failed += check("its stop, outside the desktop", joined(desktop.stop_arguments),
                    "C:\\fumarole\\fumarole-launch.exe|--stop|" + desktop.token);
    fs::remove_all(root);
    return failed == 0 ? 0 : 1;
}
