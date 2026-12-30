# QR sign-in on the Mac fails with "libpng init failed"

Status: resolved 2026-12-30.

Found 2026-12-01 on the Mac by mac-rc: fumarole's CMake found Mono.framework's `png.h` (libpng
1.4.12, `/Library/Frameworks/Mono.framework/Headers`; CMake searches frameworks first) but links
Homebrew's libpng 1.6.58, so the QR code's PNG fails at init. Fix in fumarole's CMake: find libpng
with `CMAKE_FIND_FRAMEWORK LAST` (or through pkg-config) so headers and library agree.

Fixed 2026-12-30: `CMakeLists.txt` sets `CMAKE_FIND_FRAMEWORK LAST` on macOS. The macOS package drew its QR code (296x296 PNG) on
the Mac that has Mono.framework. A build tree configured before keeps the old path in its cache; unset `PNG_PNG_INCLUDE_DIR` there.
