#pragma once

// What the host (`wine_launch.cpp`) and fumarole-launch.exe agree on: the names of the binaries
// staged in the prefix's C:\fumarole, and the environment the host passes the launcher.
namespace fumarole::launch {

inline constexpr const char* kLauncherName = "fumarole-launch.exe";
// The 64-bit launcher, used for a 64-bit SteamStub game so it can inject a 64-bit DLL into the
// same-bitness game (docs/plans/steamstub-signed-shell.md).
inline constexpr const char* kLauncher64Name = "fumarole-launch64.exe";
// Where fumarole's steamclient in the game's process logs (CMake's LUCENT_LOG_FILE_ENV).
inline constexpr const char* kLogFileVariable = FUMAROLE_LOG_FILE_VARIABLE;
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
// The game's executable, which the scripts are judged by, also when the launcher starts it
// through another program (FNA's loader).
inline constexpr const char* kGameVariable = "FUMAROLE_GAME";
inline constexpr const wchar_t* kGameVariableW = L"FUMAROLE_GAME";

// A SteamStub game needs Valve's own signed steamclient to pass the DRM's signature check. When
// this is set to the Windows directory holding the genuine steamclient (and its tier0/vstdlib),
// the launcher runs in shell mode: it points ActiveProcess at the genuine steamclient, starts the
// game suspended, injects fumarole's steamclient to redirect the genuine CreateInterface to
// fumarole, then resumes (docs/plans/steamstub-signed-shell.md).
inline constexpr const char* kGenuineSteamclientDirVariable = "FUMAROLE_GENUINE_STEAMCLIENT_DIR";
inline constexpr const wchar_t* kGenuineSteamclientDirVariableW =
    L"FUMAROLE_GENUINE_STEAMCLIENT_DIR";
// The genuine steamclient file names inside that directory, by bitness.
inline constexpr const wchar_t* kGenuineSteamClientNameW = L"steamclient.dll";
inline constexpr const wchar_t* kGenuineSteamClient64NameW = L"steamclient64.dll";

} // namespace fumarole::launch
