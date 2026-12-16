#pragma once

#include "config/config.h"
#include "content/installer.h"

#include <cstdint>
#include <optional>
#include <string>

// `installed`, `install`, `updates`, `update`, `verify`, `repair` and `uninstall`: the builds on
// disk.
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

// `<appid> [--os OS] [--path DIR] [--json]`.
std::optional<InstallArguments> parse_install(int argc, char** argv);
// `<appid> [--os OS] [--json]`, the json flag only where `json_allowed`.
std::optional<BuildArguments> parse_build(int argc, char** argv, bool json_allowed);

int installed(const Config& config, bool json);
int install(const Config& config, const InstallArguments& arguments);
int updates(const Config& config, bool json);
int update(const Config& config, const BuildArguments& arguments);
int verify(const Config& config, const BuildArguments& arguments);
int repair(const Config& config, const BuildArguments& arguments);
int uninstall(const Config& config, const BuildArguments& arguments);

} // namespace fumarole::cli
