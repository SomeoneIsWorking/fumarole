#include "launcher/steamstub_start.h"

#include "launcher/active_process.h"
#include "launcher/process_inject.h"

namespace fumarole::launcher {

bool ready_steamstub_program(const PROCESS_INFORMATION& process, const std::wstring& genuine_dir,
                             const std::wstring& steamclient) {
    if (!ActiveProcess().open_steamstub_view(process.dwProcessId, genuine_dir)) {
        return false;
    }
    return inject_dll(process.hProcess, steamclient);
}

} // namespace fumarole::launcher
