#pragma once

// What the host (`wine_launch.cpp`) and fumarole-launch.exe agree on: the names of the binaries
// staged in the prefix's C:\fumarole, and the environment the host passes the launcher.
namespace fumarole::launch {

inline constexpr const char* kLauncherName = "fumarole-launch.exe";
// Not steamclient(64).dll: a Proton runner's loader answers that name with its own lsteamclient.
inline constexpr const char* kSteamClientName = "fumarole-steamclient.dll";
inline constexpr const char* kSteamClient64Name = "fumarole-steamclient64.dll";
inline constexpr const wchar_t* kSteamClientNameW = L"fumarole-steamclient.dll";
inline constexpr const wchar_t* kSteamClient64NameW = L"fumarole-steamclient64.dll";

// The install scripts to run before the game: Windows paths alternating script, then its
// %INSTALLDIR%, separated by '|' (no Windows path holds one).
inline constexpr const char* kInstallScriptsVariable = "FUMAROLE_INSTALL_SCRIPTS";
inline constexpr const wchar_t* kInstallScriptsVariableW = L"FUMAROLE_INSTALL_SCRIPTS";
inline constexpr wchar_t kInstallScriptsSeparator = L'|';

} // namespace fumarole::launch
