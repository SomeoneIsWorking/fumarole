#pragma once

#include <string>

// Some games start through a small launcher of their own (Resident Evil 5's Launcher.exe), which
// carries no SteamStub and starts the program that does. Windows only.
namespace fumarole::steamclient {

// From here on, every SteamStub program this process starts through its CreateProcess imports is
// readied as fumarole-launch readies one it starts itself (launcher/steamstub_start.h).
void ready_started_programs(const std::wstring& genuine_dir);

} // namespace fumarole::steamclient
