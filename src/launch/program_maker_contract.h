#pragma once

// What the host (`program_maker.cpp`) and fumarole-make-program.exe agree on.
//
// `fumarole-make-program.exe <Windows path of Valve's files> <app id>` reads the account as
// `account_json`'s one line on stdin and has Steam make the app's marked programs in that folder's
// `steamapps`. It writes one `kReportPrefix <step>` line on stdout per step, everything else on
// stdout being Valve's library talking. When stdin closes, its caller is gone and it ends.
namespace fumarole::launch {

inline constexpr const char* kProgramMakerName = "fumarole-make-program.exe";
inline constexpr const char* kReportPrefix = "fumarole-make-program: ";

inline constexpr const char* kStepSigningIn = "signing-in";
inline constexpr const char* kStepMaking = "making";
// Another game or a holder runs in this prefix's Wine session, which goes on after this program.
inline constexpr const char* kStepSessionShared = "session-shared";
// `failed <reason>`: why the exit status is not 0.
inline constexpr const char* kStepFailed = "failed ";

// How long the program gives itself; the host waits a little longer before it ends it.
inline constexpr unsigned kProgramMakerSeconds = 240;

} // namespace fumarole::launch
