// popcap_prefix_check.exe <empty folder>: readies the prefix for made-up PopCap games written to
// the folder, and reads the registry back as such a game and Wine do. Each run needs a new prefix.
// Exit 0 when all holds.
#include "launcher/popcap_prefix.h"
#include "launcher/registry_link.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kStart = L"Software\\PopCap\\FumaroleCheck";
constexpr const wchar_t* kKept = L"Software\\SteamPopCap\\FumaroleCheck";
constexpr const wchar_t* kLayers =
    L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
constexpr const wchar_t* kDriver = L"Software\\Wine\\AppDefaults\\popcapgame1.exe\\X11 Driver";
constexpr DWORD kNone = ~0U;

class Checks {
  public:
    void expect(bool met, const char* what) {
        ++made_;
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed_;
        }
    }
    int result() const {
        std::printf("%d checks, %d failed\n", made_, failed_);
        return failed_ == 0 ? 0 : 1;
    }

  private:
    int made_ = 0;
    int failed_ = 0;
};

void write(const std::filesystem::path& file, const std::string& text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

void set_number(const std::wstring& key, const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_DWORD, &value, sizeof value);
}

DWORD number(const std::wstring& key, const wchar_t* name) {
    DWORD value = kNone;
    DWORD size = sizeof value;
    RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value;
}

std::wstring text(const wchar_t* key, const wchar_t* name) {
    wchar_t value[MAX_PATH] = L"";
    DWORD size = sizeof value;
    RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, value, &size);
    return value;
}

int run(const std::filesystem::path& folder) {
    Checks checks;
    const std::filesystem::path hi_res = folder / "hi-res";
    write(hi_res / "Game.exe", "popcapgame1.exe");
    write(hi_res / "compat.cfg", "function(int) GetAppDefaultRes");
    write(hi_res / "properties" / "partner.xml",
          R"(<String id="RegistryKey">SteamPopCap\FumaroleCheck</String>)");
    const std::filesystem::path older = folder / "older";
    write(older / "Game.exe", "popcapgame1.exe");
    write(older / "properties" / "partner.xml", "<Properties/>");

    // A prefix the game ran in before: its choice in one key, start-up's own in the other.
    set_number(kStart, L"HiRes", 0);
    set_number(kStart, L"OnlyAtStart", 7);
    set_number(std::wstring(kStart) + L"\\Child", L"Deep", 8);
    set_number(kKept, L"HiRes", 1);

    ready_popcap_prefix(hi_res / "Game.exe");
    checks.expect(number(kStart, L"HiRes") == 1, "start-up reads the choice that was kept");
    checks.expect(number(kKept, L"OnlyAtStart") == 7, "a value only start-up had moves over");
    checks.expect(number(std::wstring(kKept) + L"\\Child", L"Deep") == 8, "and so does a subkey");
    checks.expect(text(kLayers, L"popcapgame1.exe") == L"~ HIGHDPIAWARE", "the game is DPI-aware");
    std::printf("ReportedGpu: \"%ls\"\n", text(kDriver, L"ReportedGpu").c_str());

    set_number(kKept, L"HiRes", 0);
    checks.expect(number(kStart, L"HiRes") == 0, "a choice made in the options reaches start-up");
    ready_popcap_prefix(hi_res / "Game.exe");
    checks.expect(number(kStart, L"HiRes") == 0, "a second start keeps it");
    checks.expect(!link_registry_key(kStart, L"Software\\FumaroleCheckElsewhere"),
                  "a key that links elsewhere is left alone");

    ready_popcap_prefix(older / "Game.exe");
    checks.expect(text(kLayers, L"popcapgame1.exe").empty(),
                  "a PopCap game without compat.cfg gets no layer");
    checks.expect(text(kDriver, L"ReportedGpu").empty(), "and no reported GPU");
    RegSetKeyValueW(HKEY_CURRENT_USER, kLayers, L"popcapgame1.exe", REG_SZ, L"~ WIN7RTM",
                    sizeof L"~ WIN7RTM");
    ready_popcap_prefix(hi_res / "Game.exe");
    ready_popcap_prefix(older / "Game.exe");
    checks.expect(text(kLayers, L"popcapgame1.exe") == L"~ WIN7RTM", "a layer set by hand stays");
    return checks.result();
}

} // namespace

} // namespace fumarole::launcher

int main(int argc, char** argv) {
    if (argc != 2 || std::strcmp(argv[1], "--help") == 0) {
        std::printf("usage: popcap_prefix_check <empty folder>\nWrites made-up PopCap games to the "
                    "folder and their settings to this prefix's registry, and checks them. "
                    "Each run needs a new prefix.\n");
        return argc == 2 ? 0 : 2;
    }
    try {
        return fumarole::launcher::run(argv[1]);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "popcap_prefix_check: %s\n", error.what());
        return 1;
    }
}
