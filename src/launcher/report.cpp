#include "launcher/report.h"

#include <windows.h>

#include <cstdio>

namespace fumarole::launcher {

// Under Wine stderr is a pipe, which the CRT buffers; each line goes out before the game's.

void report(const std::wstring& what) {
    std::fwprintf(stderr, L"fumarole-launch: %ls (error %lu)\n", what.c_str(), GetLastError());
    std::fflush(stderr);
}

void note(const std::wstring& what) {
    std::fwprintf(stderr, L"fumarole-launch: %ls\n", what.c_str());
    std::fflush(stderr);
}

} // namespace fumarole::launcher
