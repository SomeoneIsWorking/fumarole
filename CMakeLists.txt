cmake_minimum_required(VERSION 3.24)
project(fumarole LANGUAGES C CXX)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(APPLE)
    # Another framework's png.h (Mono's) must not come before the library that is linked.
    set(CMAKE_FIND_FRAMEWORK LAST)
endif()

if(ANDROID)
    # The NDK puts -g on every compile. Functions and lines are enough to read a crash; the last -g counts.
    add_compile_options(-gline-tables-only -gz=zstd)
endif()

# The macOS steamclient.dylib for games' own macOS builds: a separate universal (arm64 + x86_64)
# tree that builds only the steamclient, from the pinned prefix like the Windows trees.
option(FUMAROLE_MACOS_STEAMCLIENT "Build only steamclient.dylib (macOS, universal)" OFF)
# The Linux steamclient.so for games' own Linux builds: one tree per architecture (x86_64, i386),
# built in tools/containers/linux-steamclient from the pinned prefix.
option(FUMAROLE_LINUX_STEAMCLIENT "Build only steamclient.so (Linux)" OFF)
# The program for packages: its libraries inside, from the pinned prefix, so it runs on any system as
# new as the build image.
option(FUMAROLE_STANDALONE "Build the program with its libraries inside" OFF)

if(APPLE AND (FUMAROLE_STANDALONE OR FUMAROLE_MACOS_STEAMCLIENT))
    # Everything they link is inside them or macOS's own; a search path would name the build machine's folders.
    set(CMAKE_SKIP_BUILD_RPATH ON)
endif()

if(WIN32 OR FUMAROLE_MACOS_STEAMCLIENT OR FUMAROLE_LINUX_STEAMCLIENT)
    # The Windows build is the in-process steamclient for games under Wine, the macOS and Linux
    # ones the same for those builds; their curl and zlib come from the pinned dependency prefix.
    set(ZLIB_USE_STATIC_LIBS ON)
    find_package(ZLIB REQUIRED)
    find_package(CURL CONFIG REQUIRED)
    if(WIN32)
        add_compile_definitions(_WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN= NOMINMAX)
    endif()
    # The host build's protoc generates the message code.
    set(FUMAROLE_PROTOC "" CACHE FILEPATH "Host protoc of the same protobuf release")
elseif(FUMAROLE_STANDALONE)
    if(CMAKE_CROSSCOMPILING OR APPLE)
        set(FUMAROLE_PROTOC "" CACHE FILEPATH "Host protoc of the same protobuf release")
    endif()
    set(ZLIB_USE_STATIC_LIBS ON)
    find_package(ZLIB REQUIRED)
    find_package(CURL CONFIG REQUIRED)
    find_package(PNG REQUIRED)
    find_package(Qrencode REQUIRED)
else()
    find_package(PkgConfig REQUIRED)
    if(APPLE)
        # Apple's libcurl has no WebSockets, which Steam's CM servers need; Homebrew's curl has.
        # Put it first for both FindCURL and the pkg-config lookup FindCURL does first, so the
        # whole tree links that one libcurl.
        execute_process(COMMAND brew --prefix curl OUTPUT_VARIABLE _brew_curl
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _brew_result)
        if(_brew_result EQUAL 0 AND EXISTS "${_brew_curl}/lib/pkgconfig/libcurl.pc")
            list(PREPEND CMAKE_PREFIX_PATH "${_brew_curl}")
            set(ENV{PKG_CONFIG_PATH} "${_brew_curl}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
        endif()
    endif()
    find_package(CURL QUIET)
    find_package(ZLIB QUIET)
    find_package(PNG QUIET)
    find_package(Qrencode QUIET)
    if(NOT CURL_FOUND OR NOT ZLIB_FOUND OR NOT PNG_FOUND OR NOT Qrencode_FOUND)
        message(FATAL_ERROR
            "fumarole needs libcurl, zlib, libpng and libqrencode development files. "
            "Install them with `sudo dnf install libcurl-devel zlib-ng-compat-devel libpng-devel "
            "qrencode-devel` (Fedora) or `sudo apt install libcurl4-openssl-dev zlib1g-dev "
            "libpng-dev libqrencode-dev` (Debian/Ubuntu) or `brew install curl libpng qrencode` "
            "(macOS)")
    endif()
    # Steam's CM servers are reached over secure WebSockets; a libcurl built without them signs in
    # to nothing ("Unsupported protocol").
    pkg_get_variable(_curl_protocols libcurl supported_protocols)
    if(_curl_protocols AND NOT _curl_protocols MATCHES "(^|[ ;])WSS($|[ ;])")
        message(FATAL_ERROR
            "fumarole needs a libcurl with WebSockets (wss); the one found supports only: "
            "${_curl_protocols}. On macOS, `brew install curl` (Apple's libcurl has none).")
    endif()
endif()

find_package(liblzma CONFIG REQUIRED)
find_package(zstd CONFIG REQUIRED)
find_package(MbedTLS CONFIG REQUIRED)
find_package(absl CONFIG REQUIRED)
find_package(protobuf CONFIG REQUIRED)

# Lucent is the project logger, config reader and ZIP reader. Shared, not vendored.
set(LUCENT_ROOT "$ENV{HOME}/repo/lucent" CACHE PATH "Shared Lucent checkout")
set(LUCENT_BUILD_ZIP ON)
set(LUCENT_BUILD_WINE_PREFIX ON)
# fumarole's own names: its steamclient shares the game's process with other Lucent users (mod
# loaders), which keep reading LUCENT_LOG_FILE and LUCENT_DEBUG.
set(LUCENT_CHANNEL_ENV "FUMAROLE_DEBUG")
set(LUCENT_LOG_FILE_ENV "FUMAROLE_LOG_FILE")
add_compile_definitions(FUMAROLE_LOG_FILE_VARIABLE="${LUCENT_LOG_FILE_ENV}")
add_subdirectory("${LUCENT_ROOT}" "${CMAKE_BINARY_DIR}/lucent" EXCLUDE_FROM_ALL)

include(cmake/SteamProtobufs.cmake)

add_subdirectory(src)
if(NOT CMAKE_CROSSCOMPILING AND NOT FUMAROLE_MACOS_STEAMCLIENT AND NOT FUMAROLE_LINUX_STEAMCLIENT)
    enable_testing()
    add_subdirectory(tests)
endif()
