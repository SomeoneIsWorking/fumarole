#pragma once

#include <string>

namespace fumarole::launcher {

// Runs the install scripts the host passed (launch/launcher_contract.h) as Steam's script evaluator
// does before a game starts: each `Run Process` entry whose `hasrunkey` registry key is missing
// runs its processes in order, `%INSTALLDIR%` expanded, and the key is created once every entry of
// the script succeeded. Under Wine a .NET Framework entry gets the prefix ready first
// (dotnet_on_wine.h). Returns false when a process fails, which stops the launch as Steam does.
bool run_install_scripts(const std::wstring& spec);

} // namespace fumarole::launcher
