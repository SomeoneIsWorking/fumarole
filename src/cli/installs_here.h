#pragma once

#include "config/config.h"
#include "content/installs.h"

#include <cstdint>
#include <optional>
#include <string>

// This machine's installs for the CLI's commands.
namespace fumarole::cli {

content::Installs installs_here(const Config& config);

// What a command needs of an install beyond its record.
struct InstallNeeds {
    // What Steam's own manifest of it takes (`SteamFacts`).
    bool steam_facts = false;
    // The manifests of its depots.
    bool manifests = false;
};

// fumarole's record of the build for `os` (empty: the preferred one), else Steam's install of it.
// Signs in only when something needed is not on this machine. Nothing when neither has the build.
std::optional<content::InstallRecord> find_install(const Config& config,
                                                   const content::Installs& installs,
                                                   std::uint32_t app_id, const std::string& os,
                                                   InstallNeeds needs);

} // namespace fumarole::cli
