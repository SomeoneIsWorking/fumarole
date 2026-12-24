#pragma once

#include <string>

namespace fumarole::launcher {

// Writes the registry values the game's own install scripts name, as Steam does before a game
// starts. `spec` alternates script and its %INSTALLDIR% (launch/launcher_contract.h), `language`
// is Steam's name of the game's language, which picks a value's language block. `Registry` is
// written once for a script, folder and language, so what the player changed since stays;
// `Registry If Not Present` fills in what is missing at every start. A value that needs the game's
// CD key (%CDKEY%) is left out. What cannot be written is reported and the game starts without it.
void write_script_registry(const std::wstring& spec, const std::wstring& language);

} // namespace fumarole::launcher
