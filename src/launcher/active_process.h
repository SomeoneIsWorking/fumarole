#pragma once

#include "launcher/owned_handle.h"

#include <windows.h>

#include <string>

// HKCU\Software\Valve\Steam\ActiveProcess, one per prefix and shared by every launch in it: the
// steamclient a game's steam_api loads (always fumarole's, so games started together agree) and
// the "Steam process" (`pid`) it waits for. A SteamStub game reads the genuine steamclient from a
// view of its own instead (launch/launcher_contract.h kSteamStubViewKeyW).
namespace fumarole::launcher {

class ActiveProcess {
  public:
    // Holds the prefix-wide lock on the key for this object's life; changes from launchers ending
    // at the same time then cannot interleave.
    ActiveProcess();
    ~ActiveProcess();
    ActiveProcess(const ActiveProcess&) = delete;
    ActiveProcess& operator=(const ActiveProcess&) = delete;

    // Points the key at fumarole's steamclient in `launcher_dir` with this launcher as `pid`.
    bool register_launcher(const std::wstring& launcher_dir);
    // The view the SteamStub game `game_pid` reads: the genuine steamclient in `genuine_dir`.
    bool open_steamstub_view(DWORD game_pid, const std::wstring& genuine_dir);
    void close_steamstub_view(DWORD game_pid);
    // When `pid` names this launcher, hands it to another live launcher in the prefix, or 0.
    void release();

  private:
    OwnedHandle lock_;
};

} // namespace fumarole::launcher
