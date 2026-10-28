#include "config/config.h"

#include <lucent/config.h>
#include <lucent/platform.h>

#include <charconv>
#include <stdexcept>
#include <string>

namespace fumarole {

namespace {

std::optional<std::uint32_t> parse_app_id(const std::string& text) {
    std::uint64_t value = 0;
    const auto* end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (text.empty() || ec != std::errc() || ptr != end || value == 0) {
        return std::nullopt;
    }
    // SteamGameId is a 64-bit game id whose low 24 bits are the app id.
    return static_cast<std::uint32_t>(value & 0xFFFFFFU);
}

} // namespace

Config Config::from_environment() {
    Config config;
    const std::string& home = lucent::config::text("HOME");
    if (home.empty()) {
        throw std::runtime_error("HOME is not set");
    }
    const std::string& xdg_config = lucent::config::text("XDG_CONFIG_HOME");
    std::filesystem::path config_root = xdg_config.empty() ? std::filesystem::path(home) / ".config"
                                                           : std::filesystem::path(xdg_config);
    config.config_dir_ = config_root / "fumarole";

    lucent::platform::Environment environment;
    environment.home = home;
    environment.xdg_data_home = lucent::config::text("XDG_DATA_HOME");
    environment.appdata = lucent::config::text("APPDATA");
    environment.local_appdata = lucent::config::text("LOCALAPPDATA");
    std::optional<std::filesystem::path> data =
        lucent::platform::resolve_data_directory("fumarole", environment);
    if (!data) {
        throw std::runtime_error("no data directory for this platform");
    }
    config.data_dir_ = *data;

    const std::string& scratch = lucent::config::text("FUMAROLE_SCRATCH");
    config.scratch_dir_ = scratch.empty() ? std::filesystem::current_path() / "scratch"
                                          : std::filesystem::path(scratch);

    config.app_id_ = parse_app_id(lucent::config::text("SteamAppId"));
    if (!config.app_id_) {
        config.app_id_ = parse_app_id(lucent::config::text("SteamGameId"));
    }

    const std::filesystem::path home_path(home);
    config.steam_roots_ = {
        home_path / ".local" / "share" / "Steam",
        home_path / ".steam" / "steam",
        home_path / ".var" / "app" / "com.valvesoftware.Steam" / ".local" / "share" / "Steam",
    };
    return config;
}

} // namespace fumarole
