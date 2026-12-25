#pragma once

#include "account/token_store.h"
#include "config/config.h"
#include "content/installer.h"
#include "launch/made_programs.h"
#include "launch/valve_client.h"
#include "launch/wine_launch.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fumarole::cli {

// `launch` of a game whose program Steam makes for one Windows folder (docs/launch.md, Programs
// Steam makes): the player's consent, what the making needs, the making, and its progress lines.
class SteamMadeGame {
  public:
    // `names` are the files Steam makes (launch::steam_made_files), `prefix` the one the game runs
    // in. Each step is a JSON line: on stdout with `progress`, and in the file Config::launch_steps
    // names.
    SteamMadeGame(const Config& config, const content::InstallRecord& record,
                  std::vector<std::string> names, std::filesystem::path prefix, bool progress);

    // Whether the made programs start in the prefix as it is.
    bool made() const;
    // Whether the player has agreed to the making, now or before; an agreement is kept.
    bool agreed(bool now) const;
    // The line that says what the player is asked, for a front end.
    std::string consent_json() const;
    // Fetches what is missing: the depots' programs and Valve's client files.
    void fetch(const content::Installer& installer, const kv::Node& app_info);
    // Makes the programs when they do not fit the readied prefix, and gives the install the game
    // starts from. Throws launch::ProgramNotMade.
    content::InstallRecord ready(const launch::WineLauncher& launcher,
                                 const launch::WineLaunchRequest& request,
                                 const account::StoredAccount& account);
    // The line that says the program was not made.
    void report_failure(const std::string& reason) const;

  private:
    void report(const std::string& step, std::uint64_t done = 0, std::uint64_t total = 0) const;
    void say(const std::string& line) const;
    std::filesystem::path agreement() const;

    content::InstallRecord record_;
    launch::MadePrograms programs_;
    launch::ValveClient client_;
    std::filesystem::path data_dir_;
    std::filesystem::path prefix_;
    std::filesystem::path steps_;
    bool progress_;
};

} // namespace fumarole::cli
