#include "launcher/process_inject.h"

#include "launcher/owned_handle.h"
#include "launcher/report.h"

namespace fumarole::launcher {

namespace {

// Text the launcher writes and another process reads, in memory both map. Wine writes into another
// process through wineserver's ptrace rights, which it lacks over a game in another container
// (umu); the game maps shared memory itself.
class SharedText {
  public:
    SharedText(HANDLE process, const std::wstring& text) : process_(process) {
        const auto bytes = static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t));
        const OwnedHandle section(
            CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, bytes, nullptr));
        if (!section.valid()) {
            report(L"cannot create the memory shared with the game");
            return;
        }
        void* own = MapViewOfFile(section.get(), FILE_MAP_WRITE, 0, 0, bytes);
        if (own == nullptr) {
            report(L"cannot map the memory shared with the game");
            return;
        }
        text.copy(static_cast<wchar_t*>(own), text.size());
        UnmapViewOfFile(own);
        // The SDK's import library for these needs a newer Windows than the launcher asks for.
        const HMODULE kernelbase = GetModuleHandleW(L"kernelbase.dll");
        const auto map = reinterpret_cast<decltype(&MapViewOfFile3)>(
            GetProcAddress(kernelbase, "MapViewOfFile3"));
        unmap_ = reinterpret_cast<decltype(&UnmapViewOfFile2)>(
            GetProcAddress(kernelbase, "UnmapViewOfFile2"));
        if (map == nullptr || unmap_ == nullptr) {
            report(L"this Windows cannot map memory into the game");
            return;
        }
        remote_ = map(section.get(), process_, nullptr, 0, 0, 0, PAGE_READONLY, nullptr, 0);
        if (remote_ == nullptr) {
            report(L"cannot map the DLL's path into the game");
        }
    }
    ~SharedText() {
        if (remote_ != nullptr) {
            unmap_(process_, remote_, 0);
        }
    }
    SharedText(const SharedText&) = delete;
    SharedText& operator=(const SharedText&) = delete;

    // Where the text is in the other process; null when it could not be put there.
    void* remote() const {
        return remote_;
    }

  private:
    HANDLE process_;
    decltype(&UnmapViewOfFile2) unmap_ = nullptr;
    void* remote_ = nullptr;
};

} // namespace

bool inject_dll(HANDLE process, const std::wstring& dll_path) {
    const SharedText path(process, dll_path);
    if (path.remote() == nullptr) {
        return false;
    }
    // kernel32 maps at the same address in every process of a Wine/Windows session, so the
    // launcher's LoadLibraryW address is the game's too.
    auto* load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
    const OwnedHandle thread(
        CreateRemoteThread(process, nullptr, 0, load, path.remote(), 0, nullptr));
    if (!thread.valid()) {
        report(L"cannot start the loading thread in the game");
        return false;
    }
    WaitForSingleObject(thread.get(), INFINITE);
    DWORD module_low = 0;
    GetExitCodeThread(thread.get(), &module_low);
    // The exit code is the HMODULE truncated to 32 bits; non-zero means it loaded.
    if (module_low == 0) {
        note(L"the game did not load " + dll_path);
        return false;
    }
    return true;
}

} // namespace fumarole::launcher
