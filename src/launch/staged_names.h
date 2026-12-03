#pragma once

// File names of fumarole's Windows binaries inside the prefix's C:\fumarole, shared by the host
// that stages them and the launcher that registers them.
namespace fumarole::launch {

inline constexpr const char* kLauncherName = "fumarole-launch.exe";
// Not steamclient(64).dll: a Proton runner's loader answers that name with its own lsteamclient.
inline constexpr const char* kSteamClientName = "fumarole-steamclient.dll";
inline constexpr const char* kSteamClient64Name = "fumarole-steamclient64.dll";
inline constexpr const wchar_t* kSteamClientNameW = L"fumarole-steamclient.dll";
inline constexpr const wchar_t* kSteamClient64NameW = L"fumarole-steamclient64.dll";

} // namespace fumarole::launch
