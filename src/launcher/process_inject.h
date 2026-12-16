#pragma once

#include <windows.h>

#include <string>

// Loads a DLL into another process. Used in SteamStub shell mode: the launcher starts the game
// suspended and injects fumarole's steamclient, whose DllMain redirects the genuine steamclient's
// CreateInterface to fumarole before the game's SteamStub entry runs
// (docs/plans/steamstub-signed-shell.md). The launcher and the DLL are the game's own bitness.
namespace fumarole::launcher {

// Runs LoadLibraryW(dll_path) on a new thread in `process` and waits for it. True when the module
// loaded (the remote LoadLibraryW returned non-null). The process is expected to be suspended.
bool inject_dll(HANDLE process, const std::wstring& dll_path);

} // namespace fumarole::launcher
