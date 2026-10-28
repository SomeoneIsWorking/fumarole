#include "platform/wine.h"

#include <windows.h>

namespace fumarole::platform {

std::optional<std::filesystem::path> wine_host_path(const std::string& host_path) {
    // Wine's kernel32 exports this; Windows does not.
    using ToDos = WCHAR*(CDECL*)(const char*);
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    auto to_dos = reinterpret_cast<ToDos>(GetProcAddress(kernel32, "wine_get_dos_file_name"));
    if (to_dos == nullptr || host_path.empty()) {
        return std::nullopt;
    }
    WCHAR* dos = to_dos(host_path.c_str());
    if (dos == nullptr) {
        return std::nullopt;
    }
    std::filesystem::path path(dos);
    HeapFree(GetProcessHeap(), 0, dos);
    return path;
}

} // namespace fumarole::platform
