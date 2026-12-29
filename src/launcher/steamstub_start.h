#pragma once

#include <windows.h>

#include <string>

// Readies a program for SteamStub's check of the steamclient (docs/plans/steamstub-signed-shell.md)
// between its suspended start and its first instruction. fumarole-launch does it for the program
// it starts, and fumarole's steamclient in a game's own launcher for the game that one starts
// (steamclient/child_start.h). Both are the program's own bitness.
namespace fumarole::launcher {

// Gives `process` a view of ActiveProcess naming the genuine steamclient in `genuine_dir` and
// loads `steamclient`, fumarole's, into it. False, with the reason on stderr, when either fails.
bool ready_steamstub_program(const PROCESS_INFORMATION& process, const std::wstring& genuine_dir,
                             const std::wstring& steamclient);

} // namespace fumarole::launcher
