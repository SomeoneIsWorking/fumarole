#pragma once

#include "account/licences.h"
#include "content/platform.h"
#include "kv/key_values.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launch {

// One entry of an app info's `config/launch`.
struct LaunchOption {
    std::string key;
    // Relative to the install directory, with `\` or `/` separators.
    std::string executable;
    // The game's command line after its own name, as Steam passes it.
    std::string arguments;
    // Relative to the install directory; empty means the executable's directory.
    std::string working_dir;
    std::string description;
};

// The option Steam starts without asking on the public branch: entries for the platform with no
// beta key, not Steam Deck only, and whose `ownsdlc` DLC the account owns; type `default` first,
// then `option1`, `option2`, ..., then untyped and `none`, each in key order.
std::optional<LaunchOption> choose_launch_option(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const account::Licences& licences);

// The options Steam lets the player pick between when it starts the game: of those above, the
// `default` and `optionN` ones, in that order.
std::vector<LaunchOption> offered_launch_options(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const account::Licences& licences);

} // namespace fumarole::launch
