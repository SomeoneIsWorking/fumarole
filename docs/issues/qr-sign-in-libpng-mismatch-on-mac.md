# QR sign-in on the Mac fails with "libpng init failed"

Status: open.

Found 2026-12-01 on the Mac by mac-rc: fumarole's CMake found Mono.framework's `png.h` (libpng
1.4.12, `/Library/Frameworks/Mono.framework/Headers`; CMake searches frameworks first) but links
Homebrew's libpng 1.6.58, so the QR code's PNG fails at init. Fix in fumarole's CMake: find libpng
with `CMAKE_FIND_FRAMEWORK LAST` (or through pkg-config) so headers and library agree.
