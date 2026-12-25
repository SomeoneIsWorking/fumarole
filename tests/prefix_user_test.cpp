// A prefix whose Wine changes between Proton's and another: every save is where the game looks.
#include "launch/wine_prefix.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

namespace fs = std::filesystem;
using fumarole::launch::WinePrefix;

constexpr const char* kLogin = "player";

class Checks {
  public:
    void same(const char* what, const std::string& got, const std::string& wanted) {
        if (got != wanted) {
            std::fprintf(stderr, "FAILED: %s: '%s', wanted '%s'\n", what, got.c_str(),
                         wanted.c_str());
            failed_ = true;
        }
    }
    void yes(const char* what, bool holds) {
        same(what, holds ? "yes" : "no", "yes");
    }
    bool failed() const {
        return failed_;
    }

  private:
    bool failed_ = false;
};

// `age` in hours before now.
void save(const fs::path& file, const std::string& text, int age) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << text;
    fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::hours(age));
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Machine {
    explicit Machine(const fs::path& folder) : root(folder) {
        fs::remove_all(root);
        fs::create_directories(users());
    }
    fs::path users() const {
        return root / "data" / "prefix" / "drive_c" / "users";
    }
    WinePrefix prefix() const {
        return WinePrefix::shared(root / "data", kLogin);
    }
    fs::path root;
};

// Each Wine's own name for the user reads and writes what fumarole's cloud sync does.
void expect_one_folder(Checks& checks, const Machine& machine) {
    const fs::path documents = machine.prefix().folders({}).documents;
    for (const char* user : {"steamuser", kLogin}) {
        save(machine.users() / user / "Documents" / "Game" / "now.sav", user, 0);
        checks.same("a save written under either name", text_of(documents / "Game" / "now.sav"),
                    user);
    }
}

void test_change_from_proton(Checks& checks, const fs::path& root) {
    const Machine machine(root);
    save(machine.users() / "steamuser" / "Documents" / "Game" / "a.sav", "proton", 5);
    machine.prefix().own_user_folders();
    checks.same("Proton's save under the login name",
                text_of(machine.users() / kLogin / "Documents" / "Game" / "a.sav"), "proton");
    expect_one_folder(checks, machine);
}

void test_change_to_proton(Checks& checks, const fs::path& root) {
    const Machine machine(root);
    const fs::path own = root / "home" / "Documents";
    save(own / "Game" / "a.sav", "in the player's Documents", 5);
    fs::create_directories(machine.users() / kLogin);
    fs::create_directory_symlink(own, machine.users() / kLogin / "Documents");
    save(machine.users() / kLogin / "AppData" / "Roaming" / "b.sav", "roaming", 5);
    machine.prefix().own_user_folders();
    checks.same("a plain Wine's save under Proton's name",
                text_of(machine.users() / "steamuser" / "AppData" / "Roaming" / "b.sav"),
                "roaming");
    checks.same("a save behind its link",
                text_of(machine.users() / "steamuser" / "Documents" / "Game" / "a.sav"),
                "in the player's Documents");
    expect_one_folder(checks, machine);
}

// A prefix an earlier fumarole left with a folder for each name.
void test_two_folders(Checks& checks, const fs::path& root) {
    const Machine machine(root);
    const fs::path proton = machine.users() / "steamuser";
    const fs::path plain = machine.users() / kLogin;
    const fs::path own = root / "home" / "Documents";
    save(proton / "AppData" / "Local" / "Game" / "Slot.sav", "older", 9);
    save(plain / "AppData" / "Local" / "game" / "slot.sav", "newer", 2);
    save(proton / "Saved Games" / "kept.sav", "newer", 2);
    save(plain / "Saved Games" / "kept.sav", "older", 9);
    save(proton / "Saved Games" / "kept.sav.older-player", "older still", 20);
    save(plain / "Saved Games" / "only.sav", "only here", 9);
    save(proton / "Documents" / "My Games" / "a.sav", "older", 9);
    save(proton / "Documents" / "My Games" / "b.sav", "newer", 1);
    save(own / "My Games" / "a.sav", "newer", 2);
    save(own / "My Games" / "b.sav", "older", 9);
    save(own / "My Games" / "c.sav", "new slot", 2);
    save(own / "letter.txt", "not a game's", 2);
    save(own / "Work" / "letter.txt", "not a game's", 2);
    fs::create_directory_symlink(own, plain / "Documents");

    const auto folders = machine.prefix().folders({});
    checks.same("the newer save, its name in another case",
                text_of(folders.appdata_local / "Game" / "Slot.sav"), "newer");
    checks.same("the older one kept",
                text_of(folders.appdata_local / "Game" / "Slot.sav.older-player"), "older");
    checks.same("a newer save not overwritten", text_of(folders.saved_games / "kept.sav"), "newer");
    checks.same("an older one kept before", text_of(folders.saved_games / "kept.sav.older-player"),
                "older still");
    checks.same("beside the one kept now", text_of(folders.saved_games / "kept.sav.older-player-2"),
                "older");
    checks.same("a save only one had", text_of(folders.saved_games / "only.sav"), "only here");
    checks.same("the player's Documents: a newer save",
                text_of(folders.documents / "My Games" / "a.sav"), "newer");
    checks.same("an older one", text_of(folders.documents / "My Games" / "b.sav"), "newer");
    checks.same("another slot", text_of(folders.documents / "My Games" / "c.sav"), "new slot");
    checks.yes("nothing that is no game's", !fs::exists(folders.documents / "letter.txt") &&
                                                !fs::exists(folders.documents / "Work"));
    checks.yes("the player's own files stay",
               text_of(own / "My Games" / "a.sav") == "newer" && fs::exists(own / "letter.txt"));
    checks.yes("the emptied folder stays", fs::exists(machine.users() / "player.before-joined"));

    fs::remove(folders.saved_games / "only.sav");
    machine.prefix().own_user_folders();
    checks.yes("a save the game deleted does not come back",
               !fs::exists(folders.saved_games / "only.sav"));
    expect_one_folder(checks, machine);
}

void test_new_prefix(Checks& checks, const fs::path& root) {
    const Machine machine(root);
    fs::remove_all(machine.root / "data");
    const fs::path documents = machine.prefix().folders({}).documents;
    checks.yes("nothing made without a launch", !fs::exists(machine.root / "data" / "prefix"));
    save(documents / "Game" / "cloud.sav", "from the cloud", 3);
    machine.prefix().own_user_folders();
    checks.same("a save placed before the first start",
                text_of(machine.users() / kLogin / "Documents" / "Game" / "cloud.sav"),
                "from the cloud");
    checks.yes("no folder is the player's own",
               !fs::is_symlink(machine.users() / kLogin / "Desktop") &&
                   fs::is_directory(machine.users() / kLogin / "Desktop"));
    expect_one_folder(checks, machine);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const fs::path root = fs::absolute(argv[1]);
    Checks checks;
    test_change_from_proton(checks, root / "from-proton");
    test_change_to_proton(checks, root / "to-proton");
    test_two_folders(checks, root / "two-folders");
    test_new_prefix(checks, root / "new");
    return checks.failed() ? 1 : 0;
}
