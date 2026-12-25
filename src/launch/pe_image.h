#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace fumarole::launch {

// Whether the PE file at `path` is a .NET program: its optional header has a CLR runtime header
// (data directory 14). False for a native program or an unreadable file.
bool is_dotnet_program(const std::filesystem::path& path);

// Whether the PE file at `path` is wrapped by SteamStub's DRM: it has a `.bind` section, where the
// stub's loader and encrypted payload sit (docs/issues/steamstub-load-error-3.md). False for an
// unwrapped program or an unreadable file.
bool has_steamstub(const std::filesystem::path& path);

// Whether the PE file at `path` is a 64-bit (PE32+) program. False for 32-bit or an unreadable
// file.
bool is_64bit_program(const std::filesystem::path& path);

// What the PE file at `path` runs on: `arm64` or `x86_64`; empty for anything else.
std::string processor_of(const std::filesystem::path& path);

// The bytes of the PE file's raw data resource (RT_RCDATA) called `name`; none when it has no such
// resource or cannot be read.
std::optional<std::string> data_resource(const std::filesystem::path& path, std::string_view name);

} // namespace fumarole::launch
