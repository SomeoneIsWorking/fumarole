# Windows with llvm-mingw: clang, lld, libc++ and mingw-w64's headers and import libraries.
# FUMAROLE_WINDOWS_ARCH picks x86 (i686) or x86_64; bootstrap.py (tools/fumarole_tools/deps.py)
# downloads the pinned release and names it in FUMAROLE_LLVM_MINGW_ROOT.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES FUMAROLE_WINDOWS_ARCH FUMAROLE_LLVM_MINGW_ROOT)

if(FUMAROLE_WINDOWS_ARCH STREQUAL "x86")
    set(CMAKE_SYSTEM_PROCESSOR X86)
    set(_target i686-w64-mingw32)
elseif(FUMAROLE_WINDOWS_ARCH STREQUAL "x86_64")
    set(CMAKE_SYSTEM_PROCESSOR AMD64)
    set(_target x86_64-w64-mingw32)
else()
    message(FATAL_ERROR "FUMAROLE_WINDOWS_ARCH must be x86 or x86_64")
endif()
if(NOT FUMAROLE_LLVM_MINGW_ROOT)
    message(FATAL_ERROR "FUMAROLE_LLVM_MINGW_ROOT must name an llvm-mingw release")
endif()

set(_bin "${FUMAROLE_LLVM_MINGW_ROOT}/bin")
set(CMAKE_C_COMPILER "${_bin}/${_target}-clang")
set(CMAKE_CXX_COMPILER "${_bin}/${_target}-clang++")
set(CMAKE_RC_COMPILER "${_bin}/${_target}-windres")
set(CMAKE_AR "${_bin}/llvm-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB "${_bin}/llvm-ranlib" CACHE FILEPATH "")

# Debug information goes into a .pdb beside the binary.
foreach(_language C CXX)
    set(CMAKE_${_language}_FLAGS_RELWITHDEBINFO_INIT "-gcodeview")
endforeach()
# The C++ runtime goes inside: a game's folder carries none.
foreach(_kind EXE SHARED MODULE)
    set(CMAKE_${_kind}_LINKER_FLAGS_INIT "-static")
    set(CMAKE_${_kind}_LINKER_FLAGS_RELWITHDEBINFO_INIT "-Wl,--pdb=")
endforeach()

# Libraries, headers and packages come only from CMAKE_PREFIX_PATH (the Windows dependency
# prefixes) and the toolchain, never from the host; programs (ninja, protoc) come from the host.
set(CMAKE_FIND_ROOT_PATH ${CMAKE_PREFIX_PATH} "${FUMAROLE_LLVM_MINGW_ROOT}/${_target}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_USE_PACKAGE_REGISTRY OFF)
set(ENV{PKG_CONFIG_LIBDIR} "")
