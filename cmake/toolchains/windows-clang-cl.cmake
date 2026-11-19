# Windows with clang-cl, lld-link, the static MSVC CRT and the Windows SDK from an `xwin splat` tree.
# FUMAROLE_WINDOWS_ARCH picks x86 (i686) or x86_64; each arch has its own xwin tree.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES FUMAROLE_WINDOWS_ARCH FUMAROLE_XWIN_ROOT)

if(NOT FUMAROLE_WINDOWS_ARCH)
    set(FUMAROLE_WINDOWS_ARCH "$ENV{FUMAROLE_WINDOWS_ARCH}")
endif()
if(FUMAROLE_WINDOWS_ARCH STREQUAL "x86")
    set(CMAKE_SYSTEM_PROCESSOR X86)
    set(_target i686-pc-windows-msvc)
    set(_xwin_default "$ENV{HOME}/.local/share/xwin-x86")
elseif(FUMAROLE_WINDOWS_ARCH STREQUAL "x86_64")
    set(CMAKE_SYSTEM_PROCESSOR AMD64)
    set(_target x86_64-pc-windows-msvc)
    set(_xwin_default "$ENV{HOME}/.local/share/xwin")
else()
    message(FATAL_ERROR "FUMAROLE_WINDOWS_ARCH must be x86 or x86_64")
endif()
if(NOT FUMAROLE_XWIN_ROOT)
    set(FUMAROLE_XWIN_ROOT "${_xwin_default}")
endif()
if(NOT EXISTS "${FUMAROLE_XWIN_ROOT}/crt/lib/${FUMAROLE_WINDOWS_ARCH}")
    message(FATAL_ERROR
        "No ${FUMAROLE_WINDOWS_ARCH} Windows SDK at ${FUMAROLE_XWIN_ROOT}. Install xwin "
        "(`cargo install xwin --locked`) and run `xwin --accept-license --arch "
        "${FUMAROLE_WINDOWS_ARCH} splat --output ${FUMAROLE_XWIN_ROOT}`")
endif()

# Homebrew's llvm is keg-only on macOS, so clang-cl, llvm-rc, llvm-mt and llvm-lib are looked for
# in its bin directory too.
set(_llvm_hints "")
if(CMAKE_HOST_APPLE)
    execute_process(COMMAND brew --prefix llvm OUTPUT_VARIABLE _brew_llvm
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(_brew_llvm)
        list(APPEND _llvm_hints "${_brew_llvm}/bin")
    endif()
endif()
foreach(_tool clang-cl lld-link llvm-rc llvm-mt llvm-lib)
    string(MAKE_C_IDENTIFIER "FUMAROLE_${_tool}" _var)
    find_program(${_var} ${_tool} HINTS ${_llvm_hints} NO_CMAKE_FIND_ROOT_PATH)
    if(NOT ${_var})
        message(FATAL_ERROR "No ${_tool} on PATH or in ${_llvm_hints}; on macOS `brew install llvm lld`")
    endif()
endforeach()

set(CMAKE_C_COMPILER ${FUMAROLE_clang_cl})
set(CMAKE_CXX_COMPILER ${FUMAROLE_clang_cl})
set(CMAKE_C_COMPILER_TARGET ${_target})
set(CMAKE_CXX_COMPILER_TARGET ${_target})
set(CMAKE_LINKER ${FUMAROLE_lld_link})
set(CMAKE_RC_COMPILER ${FUMAROLE_llvm_rc})
set(CMAKE_MT ${FUMAROLE_llvm_mt})
set(CMAKE_AR ${FUMAROLE_llvm_lib})

set(_flags "-fuse-ld=lld")
foreach(dir crt/include sdk/include/ucrt sdk/include/um sdk/include/shared)
    string(APPEND _flags " /imsvc \"${FUMAROLE_XWIN_ROOT}/${dir}\"")
endforeach()
set(CMAKE_C_FLAGS_INIT "${_flags}")
set(CMAKE_CXX_FLAGS_INIT "${_flags} /EHsc")
set(_link "")
foreach(dir crt/lib sdk/lib/um sdk/lib/ucrt)
    string(APPEND _link " /libpath:\"${FUMAROLE_XWIN_ROOT}/${dir}/${FUMAROLE_WINDOWS_ARCH}\"")
endforeach()
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_link}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_link}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_link}")

# Static CRT: a game's folder need not carry the Visual C++ redistributable. xwin has release only.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

# Libraries, headers and packages come only from CMAKE_PREFIX_PATH (the Windows dependency
# prefixes), never from the host; programs (ninja, protoc) come from the host.
set(CMAKE_FIND_ROOT_PATH ${CMAKE_PREFIX_PATH})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_USE_PACKAGE_REGISTRY OFF)
set(ENV{PKG_CONFIG_LIBDIR} "")
