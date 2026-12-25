#pragma once

#include "content/install_store.h"
#include "content/platform.h"
#include "content/steam_installs.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fumarole::content {

// Steam has the install in memory, so nothing of it may change until the player closes Steam.
class SteamRunning : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// How the desktop Steam client sees an install after fumarole finished with it.
enum class SteamView : std::uint8_t {
    // Not one of its games: outside its libraries, or a build it would replace with another OS's.
    None,
    // The same install as Steam's.
    Shared,
    // Shared, and shown once the running Steam has been started again.
    SharedAtNextStart,
    // Steam made a manifest of its own meanwhile and runs, so it was left alone.
    Held,
};

// The desktop Steam client's libraries on this machine: where a build goes in them, which build
// Steam would keep there, and its manifests as fumarole changes them.
class SteamLibraries {
  public:
    // The libraries of `steam_roots` that are there now. `choice` is the file naming the library
    // new installs go to; `running` tells whether the Steam client runs, `system` is
    // the OS it runs on.
    SteamLibraries(const std::vector<std::filesystem::path>& steam_roots,
                   std::filesystem::path choice, std::function<bool()> running,
                   std::string system = host_os());

    // Steam's own first.
    const std::vector<std::filesystem::path>& all() const {
        return libraries_;
    }
    // The library `dir` is, if any.
    std::optional<std::filesystem::path> known(const std::filesystem::path& dir) const;
    // The same, or throws naming the ones there are when it is none.
    std::filesystem::path resolve(const std::filesystem::path& dir) const;
    // The library chosen for new installs, else Steam's own first; nothing without Steam. It may
    // be on a drive that is not there.
    std::optional<std::filesystem::path> default_library() const;
    void choose_default(const std::filesystem::path& dir) const;
    // The library whose games folder holds `folder`.
    std::optional<std::filesystem::path> holding(const std::filesystem::path& folder) const;

    // Steam's install of the app, a finished one before one under way.
    std::optional<SteamInstall> find(std::uint32_t app_id) const;
    // Every app Steam has fully installed, each once.
    std::vector<SteamInstall> installed() const;

    // The compatibility tool the player chose for the app in Steam; empty when none.
    std::string chosen_tool(std::uint32_t app_id) const;
    // Whether Steam would keep `record`'s build as its install of the app: the build it has, else
    // the one it would download.
    bool keeps(const InstallRecord& record) const;
    // Where `record`'s build goes in `library`: Steam's folder for the app when it keeps this
    // build, else one of its own beside it.
    std::filesystem::path folder_in(const std::filesystem::path& library,
                                    const InstallRecord& record) const;
    // Where a new install of `record`'s build goes: Steam's install of it, else `library`, else
    // the default one; nothing without Steam.
    std::optional<std::filesystem::path>
    place(const InstallRecord& record, const std::optional<std::filesystem::path>& library) const;

    // Whether `record.path` is Steam's folder of another build of the app.
    bool holds_other_build(const InstallRecord& record) const;
    // Throws when `record.path` is not this build's to write: it holds Steam's other build of the
    // app, or Steam has this build in another library. `leaving` is the folder a move empties.
    void check_folder(const InstallRecord& record, const std::filesystem::path& leaving = {}) const;
    // Throws when Steam's install in `folder` cannot be changed now: `SteamRunning`, or Steam is
    // still downloading it.
    void check_idle(std::uint32_t app_id, const std::filesystem::path& folder) const;
    // The "AppState" Steam has of the install in `folder`; empty when it has none.
    kv::Node state_at(std::uint32_t app_id, const std::filesystem::path& folder) const;
    // Removes Steam's manifest of the install in `folder`, so an unfinished change is not taken for
    // a whole game.
    void withdraw(std::uint32_t app_id, const std::filesystem::path& folder) const;
    // Writes Steam's manifest of the finished `record` when Steam keeps this build there, and keeps
    // it in `record.steam_state`.
    SteamView publish(InstallRecord& record,
                      const std::map<std::uint32_t, std::string>& scripts) const;

  private:
    // Steam's install of the app whose folder is `folder`.
    std::optional<SteamInstall> install_at(std::uint32_t app_id,
                                           const std::filesystem::path& folder) const;

    std::vector<std::filesystem::path> roots_;
    std::vector<std::filesystem::path> libraries_;
    std::filesystem::path choice_;
    std::function<bool()> running_;
    std::string system_;
};

// Whether two folders are the same, however each is spelt.
bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b);

} // namespace fumarole::content
