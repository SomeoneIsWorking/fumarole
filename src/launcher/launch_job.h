#pragma once

#include "launcher/owned_handle.h"

#include <windows.h>

#include <optional>
#include <string>

// One launch's processes in the shared prefix: the launcher, the redistributables it runs and the
// game with everything the game starts, held in one Windows job object. Stopping the launch ends
// them and nothing else; Wine's shared processes (wineserver, services.exe, explorer.exe) stay
// outside every game's job (docs/plans/concurrent-games-one-prefix.md).
namespace fumarole::launcher {

class LaunchJob {
  public:
    // Brings up the session's explorer first (GetDesktopWindow), so it is not started from inside
    // the job, then puts this process in a new job that ends with it (KILL_ON_JOB_CLOSE): whatever
    // kills the launcher also ends its game. With a token, `--stop <token>` reaches stop_event().
    // Nullopt, reported, when the job cannot be made.
    static std::optional<LaunchJob> enter(const std::wstring& token);

    // Set by `--stop <token>`; null when the launch has no token.
    HANDLE stop_event() const {
        return stop_.get();
    }

    // The job itself, for asking whether a process belongs to this launch.
    HANDLE handle() const {
        return job_;
    }

    // Ends every process in the job, this launcher included, with `exit_code`.
    [[noreturn]] void end(int exit_code);

  private:
    // Never closed here: that would end this process too, before it has given its exit status.
    HANDLE job_ = nullptr;
    // Owned for the launcher's life; `--stop` waits for it to be abandoned.
    OwnedHandle alive_;
    OwnedHandle stop_;
};

// `fumarole-launch.exe --stop <token>`: signals that launch's stop and waits until its launcher
// is gone. 0 when it ended, kNoSuchLaunchExitCode when no launch has that token, 1 on a timeout.
int stop_launch(const std::wstring& token);

} // namespace fumarole::launcher
