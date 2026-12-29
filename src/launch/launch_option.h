#pragma once

#include "content/platform.h"
#include "kv/key_values.h"

#include <cstdint>
#include <filesystem>
#include <functional>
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
    // Relative to the install directory; empty means the install directory itself.
    std::string working_dir;
    std::string description;
};

// Whether the account owns an app.
using Owns = std::function<bool(std::uint32_t)>;

// The option Steam starts without asking on the public branch: entries for the platform with no
// beta key, not Steam Deck only, and whose `ownsdlc` DLC the account owns; type `default` first,
// then `option1`, `option2`, ..., then untyped and `none`, each in key order.
std::optional<LaunchOption>
choose_launch_option(const kv::Node& app_info, const content::Platform& platform, const Owns& owns);

// What the player may pick between when the game starts, best first: of those above the `default`
// and `optionN` ones, which Steam asks about, and the other programs an untyped entry describes,
// such as a configuration tool, which Steam keeps in its menu for the game. Where only the latter
// stand beside the option of `choose_launch_option`, that one comes first.
std::vector<LaunchOption> offered_launch_options(const kv::Node& app_info,
                                                 const content::Platform& platform,
                                                 const Owns& owns);

// A launcher to pass over: `from` in an option's program is `to`, both with `/` separators.
struct ProgramSwap {
    std::string from;
    std::string to;
};

// The swaps `text` lists, FROM and TO alternating, joined by `|`.
std::vector<ProgramSwap> program_swaps(std::string_view text);

// Starts the game itself where an entry of `swaps` names the option's program, ignoring ASCII case.
// An install without the other program keeps its own, with a warning.
void swap_program(LaunchOption& option, const std::filesystem::path& install,
                  const std::vector<ProgramSwap>& swaps);

} // namespace fumarole::launch
