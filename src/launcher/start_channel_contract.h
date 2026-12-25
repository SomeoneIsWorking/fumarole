#pragma once

#include <windows.h>

// The named objects of the start check, as the games have them (read in Lara Croft and the
// Guardian of Light's lcgol.exe, 0x6a38e0 and 0x754d50).
namespace fumarole::launcher {

inline constexpr const wchar_t* kStartRequestMemory = L"STEAM_DRM_IPC";
inline constexpr DWORD kStartRequestSize = 0x1000;
// Counts the requests written.
inline constexpr const wchar_t* kStartRequestWritten = L"STEAM_DIPC_CONSUME";
// 1 while the memory is free for a request. The spelling is Valve's.
inline constexpr const wchar_t* kStartRequestFree = L"SREAM_DIPC_PRODUCE";
inline constexpr LONG kStartRequestLimit = 512;

// A request: this head, then three texts, each closed by a zero: a file with the game's own account
// of its start, `<game>.<pid><kStartFileSuffix>`, which Steam reads and deletes, the
// event it waits on, `<kStartEventPrefix><pid>_<address>`, and the event it sets when it ends.
struct StartRequestHead {
    DWORD pid;
    DWORD address;
};
inline constexpr const char* kStartFileSuffix = ".STEAMSTART";
inline constexpr const char* kStartEventPrefix = "STEAM_START_ACK_EVENT_";

} // namespace fumarole::launcher
