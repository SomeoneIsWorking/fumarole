#pragma once

#include "config/config.h"
#include "content/installer.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

// `installed`, `install`, `update`, `verify`, `repair`, `move`, `uninstall` and `libraries`: the
// builds on disk and where they go.
namespace fumarole::cli {

struct InstallArguments {
    content::InstallRequest request;
    bool json = false;
};

struct BuildArguments {
    std::uint32_t app_id = 0;
    std::string os;
    bool json = false;
};

struct MoveArguments {
    BuildArguments build;
    std::filesystem::path library;
};

struct LibrariesArguments {
    // The library to make the default for new installs.
    std::optional<std::filesystem::path> choose;
    bool json = false;
};

// `<appid> [--os OS] [--library DIR | --path DIR] [--json]`.
std::optional<InstallArguments> parse_install(int argc, char** argv);
// `<appid> [--os OS] [--json]`, the json flag only where `json_allowed`.
std::optional<BuildArguments> parse_build(int argc, char** argv, bool json_allowed);
// `<appid> [--os OS] --library DIR [--json]`.
std::optional<MoveArguments> parse_move(int argc, char** argv);
// `[--default DIR] [--json]`.
std::optional<LibrariesArguments> parse_libraries(int argc, char** argv);

int installed(const Config& config, bool json);
int install(const Config& config, const InstallArguments& arguments);
int update(const Config& config, const BuildArguments& arguments);
int verify(const Config& config, const BuildArguments& arguments);
int repair(const Config& config, const BuildArguments& arguments);
int move(const Config& config, const MoveArguments& arguments);
int libraries(const Config& config, const LibrariesArguments& arguments);
int uninstall(const Config& config, const BuildArguments& arguments);

} // namespace fumarole::cli
