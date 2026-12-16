#include "launcher/launch_job.h"

#include "launch/launcher_contract.h"
#include "launcher/report.h"

#include <cstdlib>
#include <vector>

namespace fumarole::launcher {

namespace {

// How long `--stop` waits for the launcher to go after it signalled the stop.
constexpr DWORD kStopWaitMilliseconds = 30000;
// How many times end() lists and ends the job's other processes, and how many one list holds.
constexpr int kTerminatePasses = 16;
constexpr DWORD kListedProcesses = 256;

std::wstring stop_event_name(const std::wstring& token) {
    return L"fumarole-stop-" + token;
}

std::wstring alive_mutex_name(const std::wstring& token) {
    return L"fumarole-launch-" + token;
}

// Ends every process in `job` but this one, until none is left: a process may start another while
// the list is read.
void terminate_others(HANDLE job, int exit_code) {
    const DWORD self = GetCurrentProcessId();
    for (int pass = 0; pass < kTerminatePasses; ++pass) {
        std::vector<ULONG_PTR> buffer(kListedProcesses + 2);
        auto* list = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST*>(buffer.data());
        list->NumberOfAssignedProcesses = kListedProcesses;
        if (QueryInformationJobObject(job, JobObjectBasicProcessIdList, list,
                                      static_cast<DWORD>(buffer.size() * sizeof(ULONG_PTR)),
                                      nullptr) == 0 &&
            GetLastError() != ERROR_MORE_DATA) {
            report(L"cannot list the launch's processes");
            return;
        }
        bool others = false;
        for (DWORD index = 0; index < list->NumberOfProcessIdsInList; ++index) {
            const auto pid = static_cast<DWORD>(list->ProcessIdList[index]);
            if (pid == self) {
                continue;
            }
            others = true;
            const OwnedHandle process(OpenProcess(PROCESS_TERMINATE, FALSE, pid));
            if (process.valid()) {
                TerminateProcess(process.get(), static_cast<UINT>(exit_code));
            }
        }
        if (!others) {
            return;
        }
    }
}

} // namespace

std::optional<LaunchJob> LaunchJob::enter(const std::wstring& token) {
    // Wine starts explorer.exe from the first process that asks for the desktop, inside that
    // process's job; asking here keeps it out of this one.
    GetDesktopWindow();
    LaunchJob launch;
    launch.job_ = OwnedHandle(CreateJobObjectW(nullptr, nullptr));
    if (!launch.job_.valid()) {
        report(L"cannot create the launch's job object");
        return std::nullopt;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (SetInformationJobObject(launch.job_.get(), JobObjectExtendedLimitInformation, &limits,
                                sizeof limits) == 0 ||
        AssignProcessToJobObject(launch.job_.get(), GetCurrentProcess()) == 0) {
        report(L"cannot put the launch in its job object");
        return std::nullopt;
    }
    if (!token.empty()) {
        launch.alive_ = OwnedHandle(CreateMutexW(nullptr, TRUE, alive_mutex_name(token).c_str()));
        launch.stop_ =
            OwnedHandle(CreateEventW(nullptr, TRUE, FALSE, stop_event_name(token).c_str()));
        if (!launch.alive_.valid() || !launch.stop_.valid()) {
            report(L"cannot create the launch's stop event");
            return std::nullopt;
        }
    }
    note(L"launch " + (token.empty() ? std::wstring(L"without a token") : token) +
         L" in its own job");
    return launch;
}

void LaunchJob::end(int exit_code) {
    // Wine's TerminateJobObject kills the calling process from the server, which loses its exit
    // code for a 64-bit launcher: the others go first, then this one ends itself.
    terminate_others(job_.get(), exit_code);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(exit_code));
    std::_Exit(exit_code);
}

int stop_launch(const std::wstring& token) {
    const OwnedHandle stop(OpenEventW(EVENT_MODIFY_STATE, FALSE, stop_event_name(token).c_str()));
    const OwnedHandle alive(OpenMutexW(SYNCHRONIZE, FALSE, alive_mutex_name(token).c_str()));
    if (!stop.valid() || !alive.valid()) {
        report(L"no launch " + token + L" runs in this prefix");
        return launch::kNoSuchLaunchExitCode;
    }
    SetEvent(stop.get());
    const DWORD waited = WaitForSingleObject(alive.get(), kStopWaitMilliseconds);
    if (waited == WAIT_ABANDONED || waited == WAIT_OBJECT_0) {
        return 0;
    }
    note(L"launch " + token + L" did not end after its stop");
    return 1;
}

} // namespace fumarole::launcher
