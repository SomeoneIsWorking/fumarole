#pragma once

#include "config/config.h"

#include <cstdint>
#include <filesystem>
#include <optional>

// `auth`, `list`, `web-session`, `ticket` and `stats`: the account and what it owns.
namespace fumarole::cli {

int auth(const Config& config, bool from_steam, const std::optional<std::filesystem::path>& qr);
int export_account(const Config& config);
int account_status(const Config& config);
int import_account(const Config& config);
int list(const Config& config, bool json);
int web_session(const Config& config);
int ticket(const Config& config, std::uint32_t app_id);
int stats(const Config& config, std::uint32_t app_id);

} // namespace fumarole::cli
