#include "launcher/launch_job.h"

#include "launch/launcher_contract.h"
#include "launcher/report.h"

#include <cstdlib>

namespace fumarole::launcher {

namespace {

// How long `--stop` waits for the launcher to go after it signalled the stop.
constexpr DWORD kStopWaitMilliseconds = 30000;

std::wstring stop_event_name(const std::wstring& token) {
    return L"fumarole-stop-" + token;
}

std::wstring alive_mutex_name(const std::wstring& token) {
    return L"fumarole-launch-" + token;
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
    TerminateJobObject(job_.get(), static_cast<UINT>(exit_code));
    // Not reached: the launcher is in the job.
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
