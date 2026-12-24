// script_registry_check.exe <empty folder>: writes a made-up game's install script to the folder,
// applies it as the launcher does and reads the registry back. Exit 0 when all holds.
#include "launcher/script_registry.h"

#include <windows.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>

namespace fumarole::launcher {

namespace {

constexpr const wchar_t* kGame = L"Software\\FumaroleCheck\\Game";
constexpr const wchar_t* kWritten = L"Software\\fumarole\\InstallScripts";
constexpr DWORD kNone = 0x7fffffffU;

// Keys in lower case, a value of each kind, language blocks, and a CD key, as games write them.
constexpr const char* kScript = R"vdf("installscript"
{
	"Registry"
	{
		"hkey_current_user\\software\\fumarolecheck\\game"
		{
			"string"
			{
				"(Default)"
                                "start"
                                "Path"
                                "%INSTALLDIR%\\game.exe"
                                "Drive"
                                "%ROOTDRIVE%"
                                "Windows"
                                "%WinDir%"
                                "Key"
                                "%CDKEY%"
                                "english" {"Locale"
                                           "1033"} "french" {"Locale"
                                                             "1036"}
}
"dword" {"Volume"
         "121"}
}
}
"Registry If Not Present" {
    "HKEY_CURRENT_USER\\Software\\FumaroleCheck\\Game" {
        "dword" {"Volume"
                 "5"
                 "Subtitles"
                 "-1"}
    }
}
})vdf";

std::wstring text(const wchar_t* name) {
    wchar_t value[MAX_PATH] = L"";
    DWORD size = sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER, kGame, name, RRF_RT_REG_SZ, nullptr, value, &size) ==
                   ERROR_SUCCESS
               ? value
               : L"(none)";
}

DWORD number(const wchar_t* name) {
    DWORD value = kNone;
    DWORD size = sizeof value;
    RegGetValueW(HKEY_CURRENT_USER, kGame, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value;
}

void set_number(const wchar_t* name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, kGame, name, REG_DWORD, &value, sizeof value);
}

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

int check(const std::filesystem::path& folder) {
    const std::filesystem::path script = folder / "installscript.vdf";
    std::ofstream(script, std::ios::binary) << kScript;
    RegDeleteTreeW(HKEY_CURRENT_USER, kGame);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kWritten, script.c_str());
    const auto apply = [&](const wchar_t* folder_named, const wchar_t* language) {
        write_script_registry(script.wstring() + L"|" + folder_named, language);
    };

    Checks checks;
    apply(L"D:\\Games\\One", L"French");
    checks.expect(text(nullptr) == L"start", "the default value");
    checks.expect(text(L"Path") == L"D:\\Games\\One\\game.exe", "the install folder");
    checks.expect(text(L"Drive") == L"D", "the drive letter");
    checks.expect(text(L"Windows").size() > 3 && text(L"Windows")[1] == L':', "the environment");
    checks.expect(text(L"Key") == L"(none)", "no made-up CD key");
    checks.expect(text(L"Locale") == L"1036", "the game's language");
    checks.expect(number(L"Volume") == 121, "a value that is there is kept");
    checks.expect(number(L"Subtitles") == 0xffffffffU, "a missing one is filled in");

    set_number(L"Volume", 7);
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kGame, L"Subtitles");
    apply(L"D:\\Games\\One", L"French");
    checks.expect(number(L"Volume") == 7, "the player's own setting stays");
    checks.expect(number(L"Subtitles") == 0xffffffffU, "a value gone since is filled in again");

    apply(L"E:\\Two", L"klingon");
    checks.expect(text(L"Path") == L"E:\\Two\\game.exe", "a moved game");
    checks.expect(text(L"Locale") == L"1033", "English for a language the script lacks");

    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\FumaroleCheck");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kWritten, script.c_str());
    return checks.result();
}

} // namespace

} // namespace fumarole::launcher

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fputs("usage: script_registry_check.exe <empty folder>\n", stderr);
        return 2;
    }
    try {
        return fumarole::launcher::check(argv[1]);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
