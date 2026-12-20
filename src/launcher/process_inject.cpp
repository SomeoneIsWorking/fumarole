#include "launcher/process_inject.h"

#include "launcher/report.h"

namespace fumarole::launcher {

bool inject_dll(HANDLE process, const std::wstring& dll_path) {
    const SIZE_T bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (remote == nullptr) {
        report(L"cannot allocate the DLL's path in the game");
        return false;
    }
    bool ok = false;
    if (WriteProcessMemory(process, remote, dll_path.c_str(), bytes, nullptr) == 0) {
        report(L"cannot write the DLL's path into the game");
    } else {
        // kernel32 maps at the same address in every process of a Wine/Windows session, so the
        // launcher's LoadLibraryW address is the game's too.
        auto* load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        HANDLE thread = CreateRemoteThread(process, nullptr, 0, load, remote, 0, nullptr);
        if (thread == nullptr) {
            report(L"cannot start the loading thread in the game");
        } else {
            WaitForSingleObject(thread, INFINITE);
            DWORD module_low = 0;
            GetExitCodeThread(thread, &module_low);
            CloseHandle(thread);
            // The exit code is the HMODULE truncated to 32 bits; non-zero means it loaded.
            ok = module_low != 0;
            if (!ok) {
                note(L"the game did not load " + dll_path);
            }
        }
    }
    VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    return ok;
}

} // namespace fumarole::launcher
