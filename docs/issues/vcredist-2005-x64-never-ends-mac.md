---
id: 41
title: The 64-bit Visual C++ 2005 installer never ends on the Mac, so the game stays at Loading
status: open
symptom: openSU's launch card says Loading and Resident Evil 5 never shows
state_items: ""
tags: launch, redistributables, vcredist, macos
created: 2026-12-28
updated: 2026-12-28
---

# The 64-bit Visual C++ 2005 installer never ends on the Mac, so the game stays at Loading

Reported 2026-12-28 on the Mac (M2 MacBook Air): Resident Evil 5 (21690) stays at Loading on its first start, under
`wine-arm64-1f91ea0-fex-829c048-dxmt-69135d6`.

From the launch's output and its processes:

- The game's install script runs Visual C++ 2005 before the game. The x86 installer ended after about 3 s.
- The x64 one (`vcredist_x64.exe /q:a`, which runs `msiexec /i vcredist.msi`) started at 18:05:24. At 18:07:10 both were
  still there, `msiexec` with 1.57 s of CPU time in all and at 0%.
- A 2 s sample of `msiexec` has its Windows thread in `NtWaitForAlertByThreadId` throughout, with no other Windows thread
  in the process. The log names no window of it.
- Its last output is `internal_ui_handler internal UI not implemented for message 0x0b000000`, which the x86 run printed too
  before it ended. The amd64 VC80 folders are in the prefix's `winsxs`.

The next Play, after the launch was cancelled, got through at 18:08: both Visual C++ 2005 installers and DirectX ended, and
`re5dx9.exe` started 29 s after the launch began. So the installer does not hang every time.

Cause not known: what that thread waits for has not been traced. The launcher waits for the installer, so the game's own
program has not started.

Recorded only, as the user asked on 2026-12-28 (Mac): no fix is started.
