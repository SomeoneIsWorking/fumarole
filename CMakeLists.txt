cmake_minimum_required(VERSION 3.24)
project(fumarole LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
    # The Windows build is the in-process steamclient for games under Wine; its curl and zlib come
    # from the pinned dependency prefix.
    set(ZLIB_USE_STATIC_LIBS ON)
    find_package(ZLIB REQUIRED)
    find_package(CURL CONFIG REQUIRED)
    add_compile_definitions(_WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    # The host build's protoc generates the message code.
    set(FUMAROLE_PROTOC "" CACHE FILEPATH "Host protoc of the same protobuf release")
else()
    find_package(PkgConfig REQUIRED)
    find_package(CURL QUIET)
    find_package(ZLIB QUIET)
    find_package(PNG QUIET)
    find_package(OpenSSL QUIET)
    pkg_check_modules(QRENCODE QUIET IMPORTED_TARGET libqrencode)
    if(NOT CURL_FOUND OR NOT ZLIB_FOUND OR NOT PNG_FOUND OR NOT QRENCODE_FOUND OR NOT OpenSSL_FOUND)
        message(FATAL_ERROR
            "fumarole needs libcurl, zlib, libpng, libqrencode and OpenSSL development files. "
            "Install them with `sudo dnf install libcurl-devel zlib-ng-compat-devel libpng-devel "
            "qrencode-devel openssl-devel` (Fedora) or `sudo apt install libcurl4-openssl-dev "
            "zlib1g-dev libpng-dev libqrencode-dev libssl-dev` (Debian/Ubuntu)")
    endif()
    find_package(liblzma CONFIG REQUIRED)
    find_package(zstd CONFIG REQUIRED)
endif()

find_package(absl CONFIG REQUIRED)
find_package(protobuf CONFIG REQUIRED)

# Lucent is the project logger, config reader and ZIP reader. Shared, not vendored.
set(LUCENT_ROOT "$ENV{HOME}/repo/lucent" CACHE PATH "Shared Lucent checkout")
set(LUCENT_BUILD_ZIP ${UNIX})
add_subdirectory("${LUCENT_ROOT}" "${CMAKE_BINARY_DIR}/lucent" EXCLUDE_FROM_ALL)

include(cmake/SteamProtobufs.cmake)

add_subdirectory(src)
