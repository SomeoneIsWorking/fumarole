#pragma once

#include "content/install_store.h"
#include "launch/wine_launch.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fumarole::launch {

// An XNA game run on the runner's FNA: the overlay folder it starts from and the environment it
// needs. The install itself is never changed.
struct FnaRoute {
    std::filesystem::path root;
    std::vector<std::pair<std::string, std::string>> environment;
};

// Overlays for XNA games on the runner's FNA, under `<data>/overlays/<appid>/<os>`.
class FnaOverlays {
  public:
    explicit FnaOverlays(std::filesystem::path data_dir);

    // The route for `command`'s game when its Wine build carries FNA (`<runner>/fna`,
    // geproton-mac's add-fna.sh) and its executable is a .NET program with an assembly beside it
    // that references `Microsoft.Xna.Framework`. The overlay mirrors the install with symlinks;
    // the install's top-level assemblies are replaced by the output of `fna/relink/fna-relink.exe`,
    // run through `command.wine` with `command.environment` (its prefix must already be updated),
    // and FNA's native libraries sit beside them. It is rebuilt when the install's build or the
    // runner's FNA (`fna/SOURCE`) changes. Throws when `fna-relink` refuses the game.
    std::optional<FnaRoute> route(const content::InstallRecord& record,
                                  const WineCommand& command) const;

  private:
    std::filesystem::path data_dir_;
};

} // namespace fumarole::launch
