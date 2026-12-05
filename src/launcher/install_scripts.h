#pragma once

#include <string>

namespace fumarole::launcher {

// Runs the install scripts the host passed (launch/launcher_contract.h) as Steam's script evaluator
// does before a game starts: each `Run Process` entry whose `hasrunkey` registry key is missing
// runs its processes in order, `%INSTALLDIR%` expanded, and the key is created once every entry of
// the script succeeded. Under Wine a .NET Framework entry gets the prefix ready first
// (dotnet_on_wine.h). Under Wine, .NET Framework entries are skipped when `game` is not a .NET
// program: Steam lists them for games that never load .NET (Unity games bring their own Mono), and
// the prefix's runtime stands in, as with Proton. Returns false when a process fails, which stops
// the launch as Steam does.
bool run_install_scripts(const std::wstring& spec, const std::wstring& game);

} // namespace fumarole::launcher
