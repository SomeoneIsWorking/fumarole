#pragma once

#include "config/config.h"

// `list`, `updates` and `library`: the games the account owns, and which installs are behind.
namespace fumarole::cli {

int list(const Config& config, bool json);
int updates(const Config& config, bool json);
// Both in one logon, as JSON: `{"owned":[...],"updates":[...]}`, each as its own command prints it.
int library(const Config& config);

} // namespace fumarole::cli
