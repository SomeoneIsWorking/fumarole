// What a PopCap Steam game's own files say about its settings.
#include "launch/popcap_wrapper.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using fumarole::launch::popcap_settings;
using fumarole::launch::PopcapSettings;

class Checks {
  public:
    void expect(bool met, const char* what) {
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed_;
        }
    }
    int result() const {
        return failed_ == 0 ? 0 : 1;
    }

  private:
    int failed_ = 0;
};

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string partner(const std::string& key) {
    return "\xef\xbb\xbf<Properties>\r\n  <String id=\"ProdName\">Game</String>\r\n" + key +
           "  <Boolean id=\"VistaCompliant\">true</Boolean>\r\n</Properties>";
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const fs::path root = fs::absolute(argv[1]);
    fs::remove_all(root);
    Checks checks;

    const fs::path hi_res = root / "hi-res" / "Game.exe";
    write(hi_res, std::string("MZ\0popcapgame1.exe\0popcapgame2.exe\0", 35) +
                      "popcapgame1.exe popcapgameX.exe popcapgame");
    write(root / "hi-res" / "properties" / "partner.xml",
          partner("  <String id=\"RegistryKey\">SteamPopCap\\Game</String>\r\n"));
    write(root / "hi-res" / "compat.cfg", "function(int) GetAppDefaultRes\n{\n}\n");
    const PopcapSettings settings = popcap_settings(hi_res);
    checks.expect(settings.processes ==
                      std::vector<std::string>{"popcapgame1.exe", "popcapgame2.exe"},
                  "the wrapper's programs, each once");
    checks.expect(settings.picks_resolution, "compat.cfg picks the resolution");
    checks.expect(settings.start_key == "Software\\PopCap\\Game", "the key read at start-up");
    checks.expect(settings.kept_key == "Software\\SteamPopCap\\Game", "the key settings stay in");
    checks.expect(fumarole::launch::popcap_wrapper_needs_changedir(root / "hi-res"),
                  "VistaCompliant needs -changedir");

    const fs::path older = root / "older" / "Game.exe";
    write(older, "popcapgame1.exe");
    write(root / "older" / "properties" / "partner.xml",
          partner("  <String id=\"RegistryKey\">PopCap\\Game</String>\r\n"));
    checks.expect(!popcap_settings(older).picks_resolution, "no compat.cfg, no resolution picked");
    checks.expect(popcap_settings(older).start_key.empty(), "one key needs no link");

    write(root / "older" / "properties" / "partner.xml", partner(""));
    checks.expect(popcap_settings(older).start_key.empty(), "no key named, no link");

    const fs::path other = root / "other" / "Game.exe";
    write(other, "popcapgame1.exe");
    checks.expect(popcap_settings(other).processes.empty(), "no partner.xml, not the wrapper");

    fs::remove_all(root);
    return checks.result();
}
