#pragma once

#include "config/config.h"
#include "launch/wine_launch.h"

#include <optional>

// `prefix start|stop`: the shared prefix's Wine session, brought up before its games or ended
// after them (launch/prefix_session.h).
namespace fumarole::cli {

struct PrefixArguments {
    bool start = false;
    launch::WineLaunchRequest request;
};

// `start|stop <appid> [--os windows] [--wine WINE] [--wrapper PROGRAM]`. Every Windows game shares
// one prefix, so the app id only has to be valid.
std::optional<PrefixArguments> parse_prefix(int argc, char** argv);

int prefix(const Config& config, const PrefixArguments& arguments);

} // namespace fumarole::cli
