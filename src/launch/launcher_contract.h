#pragma once

// What the host (`wine_launch.cpp`) and fumarole-launch.exe agree on: the names of the binaries
// staged in the prefix's C:\fumarole, and the environment the host passes the launcher.
namespace fumarole::launch {

inline constexpr const char* kLauncherName = "fumarole-launch.exe";
// The 64-bit launcher, used for a 64-bit SteamStub game so it can inject a 64-bit DLL into the
// same-bitness game (docs/plans/steamstub-signed-shell.md).
inline constexpr const char* kLauncher64Name = "fumarole-launch64.exe";
inline constexpr const wchar_t* kLauncherNameW = L"fumarole-launch.exe";
inline constexpr const wchar_t* kLauncher64NameW = L"fumarole-launch64.exe";
// Where fumarole's steamclient in the game's process logs (CMake's LUCENT_LOG_FILE_ENV).
inline constexpr const char* kLogFileVariable = FUMAROLE_LOG_FILE_VARIABLE;
// Not steamclient(64).dll: a Proton runner's loader answers that name with its own lsteamclient.
inline constexpr const char* kSteamClientName = "fumarole-steamclient.dll";
inline constexpr const char* kSteamClient64Name = "fumarole-steamclient64.dll";
inline constexpr const wchar_t* kSteamClientNameW = L"fumarole-steamclient.dll";
inline constexpr const wchar_t* kSteamClient64NameW = L"fumarole-steamclient64.dll";

// The running app's install directory, as the game sees it, and its build id, which the steamclient
// answers ISteamApps with.
inline constexpr const char* kAppInstallDirVariable = "FUMAROLE_APP_INSTALL_DIR";
inline constexpr const char* kAppBuildIdVariable = "FUMAROLE_APP_BUILD_ID";

// The install scripts to run before the game: Windows paths alternating script, then its
// %INSTALLDIR%, separated by '|' (no Windows path holds one).
inline constexpr const char* kInstallScriptsVariable = "FUMAROLE_INSTALL_SCRIPTS";
inline constexpr const wchar_t* kInstallScriptsVariableW = L"FUMAROLE_INSTALL_SCRIPTS";
inline constexpr wchar_t kInstallScriptsSeparator = L'|';
// The game's own install scripts, in the same form, and Steam's name of the game's language: the
// registry values they name are written before the game starts.
inline constexpr const char* kRegistryScriptsVariable = "FUMAROLE_REGISTRY_SCRIPTS";
inline constexpr const wchar_t* kRegistryScriptsVariableW = L"FUMAROLE_REGISTRY_SCRIPTS";
inline constexpr const char* kAppLanguageVariable = "FUMAROLE_APP_LANGUAGE";
inline constexpr const wchar_t* kAppLanguageVariableW = L"FUMAROLE_APP_LANGUAGE";
// The game's executable, which the scripts are judged by, also when the launcher starts it
// through another program (FNA's loader).
inline constexpr const char* kGameVariable = "FUMAROLE_GAME";
inline constexpr const wchar_t* kGameVariableW = L"FUMAROLE_GAME";

// Steam's folder in a prefix Steam made a program for (launch/program_maker.h). Such a program
// checks the file index of folders in the one the registry's `InstallPath` names, whenever it
// likes, so the launcher keeps that value on this folder where there is one.
inline constexpr const char* kSteamFolderName = "steam";
inline constexpr const wchar_t* kSteamFolderW = L"C:\\fumarole\\steam";
inline constexpr const wchar_t* kSteamKeyW = L"Software\\Valve\\Steam";
inline constexpr const wchar_t* kInstallPathW = L"InstallPath";

// Set when the account owns the app: the launcher then answers the start check of a game with
// Valve's Custom Executable Generation (launcher/start_channel.h).
inline constexpr const char* kStartChannelVariable = "FUMAROLE_START_CHANNEL";
inline constexpr const wchar_t* kStartChannelVariableW = L"FUMAROLE_START_CHANNEL";

// A SteamStub game needs Valve's own signed steamclient to pass the DRM's signature check. When
// this is set to the Windows directory holding the genuine steamclient (and its tier0/vstdlib),
// the launcher runs in shell mode: it starts the game suspended, gives it a SteamStub view of
// ActiveProcess naming the genuine steamclient, injects fumarole's steamclient to redirect the
// genuine CreateInterface to fumarole, then resumes (docs/plans/steamstub-signed-shell.md).
inline constexpr const char* kGenuineSteamclientDirVariable = "FUMAROLE_GENUINE_STEAMCLIENT_DIR";
inline constexpr const wchar_t* kGenuineSteamclientDirVariableW =
    L"FUMAROLE_GENUINE_STEAMCLIENT_DIR";
// The genuine steamclient file names inside that directory, by bitness.
inline constexpr const wchar_t* kGenuineSteamClientNameW = L"steamclient.dll";
inline constexpr const wchar_t* kGenuineSteamClient64NameW = L"steamclient64.dll";

// The key a game's steam_api reads its steamclient and the live "Steam process" from, under HKCU.
// Every launcher writes fumarole's own steamclient here, so games started together agree.
inline constexpr const wchar_t* kActiveProcessKeyW = L"Software\\Valve\\Steam\\ActiveProcess";
// A SteamStub game's own HKCU until its DRM first reaches fumarole: `<this>\<game pid>` holds an
// ActiveProcess key naming the genuine steamclient, and the injected steamclient points the game's
// HKEY_CURRENT_USER at it (RegOverridePredefKey). Volatile, removed when the game ends.
inline constexpr const wchar_t* kSteamStubViewKeyW = L"Software\\fumarole\\SteamStubView";
// The display the prefix's Wine session runs on (`Display`), recorded by its first launcher or
// holder. Volatile: it goes with the session.
inline constexpr const wchar_t* kSessionKeyW = L"Software\\fumarole\\Session";

// One launch's name among the launches in the prefix, set by the host. `fumarole-launch.exe --stop
// <token>` ends that launch's game and everything it started, and nothing else.
inline constexpr const char* kLaunchTokenVariable = "FUMAROLE_LAUNCH_TOKEN";
inline constexpr const wchar_t* kLaunchTokenVariableW = L"FUMAROLE_LAUNCH_TOKEN";
inline constexpr const char* kStopArgument = "--stop";
inline constexpr const wchar_t* kStopArgumentW = L"--stop";
// `fumarole-launch.exe --hold-prefix`: brings the prefix's Wine session up (wineboot, services,
// explorer), prints kPrefixReadyLine on stdout and keeps the session alive until `wineserver -k`.
inline constexpr const char* kHoldPrefixArgument = "--hold-prefix";
inline constexpr const wchar_t* kHoldPrefixArgumentW = L"--hold-prefix";
inline constexpr const char* kPrefixReadyLine = "fumarole prefix ready";
// Exit status of a launch ended by --stop (128 + SIGTERM, as a stopped host reports), of --stop
// when no such launch runs, and of a launch or holder refused because the session runs on another
// display.
inline constexpr int kStoppedExitCode = 143;
inline constexpr int kNoSuchLaunchExitCode = 3;
inline constexpr int kOtherDisplayExitCode = 4;

} // namespace fumarole::launch
