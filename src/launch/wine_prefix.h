#pragma once

#include "cloud/cloud_paths.h"

#include <filesystem>
#include <string>
#include <vector>

namespace fumarole::launch {

// The Wine prefix every fumarole game runs in, `<data>/prefix`, and the Windows user's folders in
// it. Wine populates it on the first game's start. A Wine for another processor than the one that
// made it has a prefix of its own beside it, with the same user's folders (prefix_kind.h).
class WinePrefix {
  public:
    // The shared prefix. The first use folds in the per-app prefixes (`<data>/prefixes/<appid>`)
    // earlier versions made (`adopt_app_prefixes`), and every use sees to it that each Wine's name
    // for the user leads to one folder (`join_user_folders`).
    static WinePrefix shared(const std::filesystem::path& data_dir, std::string user_name);

    // Whether the prefix `wine` opens has nothing left to fold in, join or update, so files can go
    // into the user's folders while its session starts. Changes nothing.
    static bool is_settled(const std::filesystem::path& data_dir, const std::string& user_name,
                           const std::filesystem::path& wine);

    // The prefix `wine` can open: the shared one, or its own beside that.
    static WinePrefix for_wine(const std::filesystem::path& data_dir, std::string user_name,
                               const std::filesystem::path& wine);

    // Whether other prefixes hold games' registry keys and this one was never started.
    bool lacks_carried_keys() const;
    // Brings the games' registry keys the other prefixes have newer (prefix_registry.h); nothing
    // while a Wine session runs here, which holds its registry in memory.
    void carry_keys() const;

    const std::filesystem::path& root() const {
        return root_;
    }
    // The user's folders, also before Wine has made them; `install` is the game's install folder.
    // The same folder whichever Wine runs the game.
    cloud::WindowsFolders folders(const std::filesystem::path& install) const;

    // Before Wine starts: the user has folders of its own, so a plain Wine links none of them to
    // the player's (`make_user_folders`), and a prefix beside the shared one has the same ones.
    void own_user_folders() const;
    // Makes `system32` and `syswow64` hold their own files: a link into a runner's build (Proton
    // links the prefix's DLLs into its read-only files) becomes a copy of what it points at, so an
    // installer can replace it and nothing run in the prefix reaches the runner's files.
    void own_system_files() const;
    // Whether `system32\mscoree.dll` is Microsoft's (the .NET Framework installer's), not Wine's.
    bool has_microsoft_mscoree() const;
    // Whether `wine`'s first start here will update the prefix: wineboot's rule,
    // `.update-timestamp` against the mtime of the build's wine.inf.
    bool needs_update(const std::filesystem::path& wine) const;

  private:
    WinePrefix(std::filesystem::path root, std::string user_name);

    std::filesystem::path home_;
    std::filesystem::path root_;
    std::string user_name_;
    std::vector<std::filesystem::path> others_;
};

// Folds the per-app prefixes under `prefixes` into `shared` and removes them. The one with the
// most registry settings becomes `shared` when that does not exist yet. From each other one, the
// files under `drive_c/users` and `drive_c/ProgramData` move across (symlinks to host folders are
// left; of two different files the newer stays and the older is kept as `<name>.older-<appid>`),
// and its games' HKCU keys are carried to `shared` (prefix_registry.h).
void adopt_app_prefixes(const std::filesystem::path& prefixes, const std::filesystem::path& shared);

} // namespace fumarole::launch
