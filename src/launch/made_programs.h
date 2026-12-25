#pragma once

#include "content/install_store.h"
#include "content/installer.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fumarole::launch {

// Whether Steam has made the program at `path` for someone: its `STEAM_MINSTANCE` resource, all
// zero in the program a depot holds, names whom.
bool is_steam_made(const std::filesystem::path& path);

// The programs of one app that Steam made for the shared prefix (docs/launch.md, Programs Steam
// makes), under `<data>/made-programs/<appid>`, apart from the install, which nothing here changes:
//   depot/         the programs as the depots hold them, which Steam makes them from
//   game/<folder>  the game as it starts: the made programs, and links to everything else
//   programs.vdf   which depot build and which Windows folder they were made for
class MadePrograms {
  public:
    // `names` are relative to the install (steam_made_files).
    MadePrograms(const std::filesystem::path& data_dir, const content::InstallRecord& record,
                 std::vector<std::string> names);

    const std::vector<std::string>& names() const {
        return names_;
    }
    // Where Steam makes nothing yet: the depots' own programs.
    std::filesystem::path depot_dir() const {
        return dir_ / "depot";
    }

    // Whether the depots' programs are here, of the build installed now.
    bool has_sources() const;
    // Takes what `Installer::fetch_files` put in `depot_dir()`.
    void took_sources(std::vector<content::DepotFile> files);
    // Whether the made programs are whole, of the build installed now, and made for the folders
    // `prefix` has now. A prefix made anew or copied has others.
    bool fit(const std::filesystem::path& prefix) const;
    // Takes the programs Steam made in `folder` for `prefix`. Throws when one is not made.
    void accept(const std::filesystem::path& folder, const std::filesystem::path& prefix);

    // Removes what is kept for an app that is uninstalled, files the game wrote there included.
    static void forget(const std::filesystem::path& data_dir, std::uint32_t app_id);

    // The folder the game starts from, its links brought up to the install. A file the game wrote
    // there in place of a link stays.
    std::filesystem::path game_folder() const;

  private:
    struct Program {
        content::DepotFile source;
        std::string source_sha1;
        // Empty until made.
        std::string made_sha1;
        // The prefix's folders the program may check, as they were when it was made.
        std::map<std::string, std::uint64_t> folders;
    };

    std::filesystem::path folder() const;
    bool same_build(const Program& program) const;
    const Program* program(const std::string& name) const;
    void load();
    void save() const;

    std::filesystem::path dir_;
    std::filesystem::path install_;
    std::vector<content::InstalledDepot> depots_;
    std::vector<std::string> names_;
    std::vector<Program> programs_;
};

} // namespace fumarole::launch
