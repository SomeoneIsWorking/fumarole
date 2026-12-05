#pragma once

#include "launch/wine_launch.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// An XNA game started through its runner's FNA loader, which relinks the game's assemblies to
// FNA in memory: the game's files are never changed.
struct FnaRoute {
    std::filesystem::path loader;
    std::vector<std::pair<std::string, std::string>> environment;
};

// The route for `command`'s game when its Wine build carries `fna/fna-launch.exe` (geproton-mac's
// add-fna.sh) and its executable is a .NET program with a top-level assembly beside it that
// references `Microsoft.Xna.Framework`. The loader's output goes to `<log dir>/<appid>-fna.log`.
std::optional<FnaRoute> fna_route(const WineCommand& command);

} // namespace fumarole::launch
