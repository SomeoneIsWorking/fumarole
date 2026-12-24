#pragma once

#include "kv/key_values.h"

#include <steammessages_clientserver_appinfo.pb.h>

#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace fumarole::account {

// Steam's answer to one PICS product info request, in the parts it came in.
using PicsAnswer = std::vector<CMsgClientPICSProductInfoResponse>;

// Throws unless the answer names every app asked for, known to Steam or not: a refused or limited
// request leaves them out.
void check_names_apps(const PicsAnswer& answer, std::span<const std::uint32_t> asked);

// Package info (the package's own node) by id. Packages Steam does not know or denies the token of
// are absent; throws when any other package asked for has no info.
std::map<std::uint32_t, kv::Node> package_infos(const PicsAnswer& answer,
                                                std::span<const std::uint32_t> asked);

} // namespace fumarole::account
