# bootstrap.py cannot build the Mac half without the Windows SDK

Status: open.

Reported by the Mac session (2026-12-01, Mac): on a Mac without the xwin splat (its Windows DLLs
copied from Fedora instead), bootstrap stops at the Windows trees before the `steamclient.dylib`
step, so the macOS half had to be configured by hand. The Mac half should not wait on the Windows
trees: build it first, or let a host that takes the DLLs from another machine skip them.
