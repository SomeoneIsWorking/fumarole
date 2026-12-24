// Which of an app's `config/launch` entries starts it, and which the player may pick between.
#include "launch/launch_option.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace {

using fumarole::content::Platform;

// The keys offered, joined, after the one started without asking.
std::string picked(std::string_view launch) {
    const auto info =
        fumarole::kv::parse_text("\"config\" { \"launch\" {" + std::string(launch) + "} }");
    const Platform windows{.os = "windows"};
    const auto owns = [](std::uint32_t app) {
        return app == 7;
    };
    const auto chosen = fumarole::launch::choose_launch_option(info, windows, owns);
    std::string said = (chosen ? chosen->key : "none") + ":";
    for (const auto& option : fumarole::launch::offered_launch_options(info, windows, owns)) {
        said += " " + option.key;
    }
    return said;
}

int check(const char* what, std::string_view launch, std::string_view wanted) {
    const std::string got = picked(launch);
    if (got == wanted) {
        return 0;
    }
    std::fprintf(stderr, "FAILED: %s: %s, wanted %s\n", what, got.c_str(),
                 std::string(wanted).c_str());
    return 1;
}

} // namespace

int main() {
    int failed = 0;
    failed += check("one program", R"("0" { "executable" "a.exe" })", "0:");
    failed += check(
        "a configuration tool beside the game",
        R"("0" { "executable" "a.exe" } "1" { "executable" "c.exe" "description" "Configure" })",
        "0: 0 1");
    failed += check("the same program again, or one nobody names",
                    R"("0" { "executable" "a.exe" }
                       "1" { "executable" "a.exe" "description" "Play" } "2" { "executable" "b.exe" })",
                    "0:");
    failed += check("typed ones first",
                    R"("0" { "executable" "c.exe" "description" "Configure" }
                       "1" { "executable" "v.exe" "type" "option1" }
                       "2" { "executable" "a.exe" "type" "default" })",
                    "2: 2 1 0");
    failed += check("other systems' and unowned ones left out",
                    R"("0" { "executable" "a.exe" }
                       "1" { "executable" "m" "description" "Mac" "config" { "oslist" "macos" } }
                       "2" { "executable" "d.exe" "description" "Unowned" "config" { "ownsdlc" "8" } }
                       "3" { "executable" "e.exe" "description" "Owned" "config" { "ownsdlc" "7" } })",
                    "0: 0 3");
    return failed == 0 ? 0 : 1;
}
