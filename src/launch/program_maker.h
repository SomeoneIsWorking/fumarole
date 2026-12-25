#pragma once

#include "account/token_store.h"
#include "content/install_store.h"
#include "launch/made_programs.h"
#include "launch/valve_client.h"
#include "launch/wine_launch.h"

#include <filesystem>
#include <functional>
#include <string>

namespace fumarole::launch {

// Has Steam make an app's marked programs for the shared prefix, through Valve's own client library
// in a Wine program of its own (fumarole-make-program.exe), which is gone when `make` returns.
class ProgramMaker {
  public:
    // Called with each step's name (program_maker_contract.h).
    using OnStep = std::function<void(const std::string& step)>;

    ProgramMaker(const ValveClient& client, std::filesystem::path log)
        : client_(client), log_(std::move(log)) {
    }

    // `ready` is the prefix's command environment, its prefix set up (`WineLauncher::ready`).
    // `account` signs in once more and goes to the program over its stdin alone. Throws
    // `ProgramNotMade` with Steam's reason.
    void make(MadePrograms& programs, const content::InstallRecord& record,
              const WineCommand& ready, const account::StoredAccount& account,
              const OnStep& on_step) const;
    // Empties Steam's folder in the prefix after a killed making. No making may be under way.
    static void clear(const std::filesystem::path& prefix);

  private:
    // Fills `steam` as Steam's own folder with the one game installed: Valve's files, the game's
    // manifest and the depots' programs. Returns the game's folder there.
    std::filesystem::path lay_out(const std::filesystem::path& steam, const MadePrograms& programs,
                                  const content::InstallRecord& record,
                                  const account::StoredAccount& account) const;
    void run(const content::InstallRecord& record, const WineCommand& ready,
             const account::StoredAccount& account, const OnStep& on_step) const;

    const ValveClient& client_;
    std::filesystem::path log_;
};

} // namespace fumarole::launch
