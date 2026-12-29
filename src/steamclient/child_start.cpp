#include "steamclient/child_start.h"

#include "launch/pe_image.h"
#include "launcher/steamstub_start.h"

#include <lucent/log.h>

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <filesystem>

namespace fumarole::steamclient {

namespace {

struct Start {
    std::wstring genuine_dir;
    std::wstring steamclient;
};
// Set once, before the import is redirected.
Start start;

std::wstring module_path(HMODULE module) {
    std::wstring path(MAX_PATH, L'\0');
    DWORD length = 0;
    while ((length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()))) ==
           path.size()) {
        path.resize(path.size() * 2);
    }
    path.resize(length);
    return path;
}

std::filesystem::path program_of(HANDLE process) {
    std::wstring path(32768, L'\0');
    auto length = static_cast<DWORD>(path.size());
    if (QueryFullProcessImageNameW(process, 0, path.data(), &length) == 0) {
        return {};
    }
    path.resize(length);
    return path;
}

// `process` was started suspended; `flags` are the ones its starter asked for.
void ready(const PROCESS_INFORMATION& process, DWORD flags) {
    const std::filesystem::path program = program_of(process.hProcess);
    if (launch::has_steamstub(program)) {
        if (launch::is_64bit_program(program) != (sizeof(void*) == 8)) {
            lucent::error("steamclient",
                          "SteamStub shell: {} is not of its launcher's bitness, left as it is",
                          program.filename().string());
        } else if (launcher::ready_steamstub_program(process, start.genuine_dir,
                                                     start.steamclient)) {
            lucent::info("steamclient", "SteamStub shell: readied {}, started by the game",
                         program.filename().string());
        } else {
            lucent::error("steamclient", "SteamStub shell: cannot ready {}",
                          program.filename().string());
        }
    }
    if ((flags & CREATE_SUSPENDED) == 0) {
        ResumeThread(process.hThread);
    }
}

template <class Create>
BOOL start_readied(const Create& create, DWORD flags, const PROCESS_INFORMATION* process) {
    const BOOL started = create(flags | CREATE_SUSPENDED);
    if (started != 0) {
        // The caller may read the error of a start that worked.
        const DWORD error = GetLastError();
        ready(*process, flags);
        SetLastError(error);
    }
    return started;
}

BOOL WINAPI create_process_a(LPCSTR program, LPSTR command, LPSECURITY_ATTRIBUTES process_security,
                             LPSECURITY_ATTRIBUTES thread_security, BOOL inherit, DWORD flags,
                             LPVOID environment, LPCSTR directory, LPSTARTUPINFOA startup,
                             LPPROCESS_INFORMATION process) {
    return start_readied(
        [&](DWORD all_flags) {
            return CreateProcessA(program, command, process_security, thread_security, inherit,
                                  all_flags, environment, directory, startup, process);
        },
        flags, process);
}

BOOL WINAPI create_process_w(LPCWSTR program, LPWSTR command,
                             LPSECURITY_ATTRIBUTES process_security,
                             LPSECURITY_ATTRIBUTES thread_security, BOOL inherit, DWORD flags,
                             LPVOID environment, LPCWSTR directory, LPSTARTUPINFOW startup,
                             LPPROCESS_INFORMATION process) {
    return start_readied(
        [&](DWORD all_flags) {
            return CreateProcessW(program, command, process_security, thread_security, inherit,
                                  all_flags, environment, directory, startup, process);
        },
        flags, process);
}

// The replacement for the function a program imports as `name`; null for any other.
void* replacement(const char* name) {
    if (std::strcmp(name, "CreateProcessA") == 0) {
        return reinterpret_cast<void*>(&create_process_a);
    }
    if (std::strcmp(name, "CreateProcessW") == 0) {
        return reinterpret_cast<void*>(&create_process_w);
    }
    return nullptr;
}

bool write_import(IMAGE_THUNK_DATA& slot, void* function) {
    DWORD old = 0;
    if (VirtualProtect(&slot, sizeof slot, PAGE_READWRITE, &old) == 0) {
        return false;
    }
    slot.u1.Function = reinterpret_cast<std::uintptr_t>(function);
    VirtualProtect(&slot, sizeof slot, old, &old);
    return true;
}

// How many of the program's own CreateProcess imports now lead here.
int redirect_imports() {
    auto* image = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY& imports =
        headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (imports.VirtualAddress == 0) {
        return 0;
    }
    int redirected = 0;
    const auto* library =
        reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(image + imports.VirtualAddress);
    for (; library->Name != 0; ++library) {
        // Without the table of names there is nothing to tell the functions by.
        if (library->OriginalFirstThunk == 0) {
            continue;
        }
        const auto* name =
            reinterpret_cast<const IMAGE_THUNK_DATA*>(image + library->OriginalFirstThunk);
        auto* slot = reinterpret_cast<IMAGE_THUNK_DATA*>(image + library->FirstThunk);
        for (; name->u1.AddressOfData != 0; ++name, ++slot) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) {
                continue;
            }
            const auto* imported =
                reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(image + name->u1.AddressOfData);
            void* ours = replacement(imported->Name);
            if (ours != nullptr && write_import(*slot, ours)) {
                ++redirected;
            }
        }
    }
    return redirected;
}

} // namespace

void ready_started_programs(const std::wstring& genuine_dir) {
    HMODULE own = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&create_process_w), &own);
    start = {.genuine_dir = genuine_dir, .steamclient = module_path(own)};
    if (redirect_imports() == 0) {
        lucent::warn("steamclient",
                     "SteamStub shell: this program imports no CreateProcess, so a game it starts "
                     "is not readied");
    }
}

} // namespace fumarole::steamclient
