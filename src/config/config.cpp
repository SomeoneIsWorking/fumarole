#include "config/config.h"

#include "launch/dll_overrides.h"
#include "launch/launcher_contract.h"

#ifdef _WIN32
#include "platform/wine.h"
#endif

#include <lucent/config.h>
#include <lucent/platform.h>

#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif

#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fumarole {

namespace {

// A whole decimal number above 0.
std::optional<std::uint64_t> parse_number(const std::string& text) {
    std::uint64_t value = 0;
    const auto* end = text.data() + text.size();
    auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (text.empty() || ec != std::errc() || ptr != end || value == 0) {
        return std::nullopt;
    }
    return value;
}

std::optional<std::uint32_t> parse_app_id(const std::string& text) {
    const std::optional<std::uint64_t> value = parse_number(text);
    if (!value) {
        return std::nullopt;
    }
    // SteamGameId is a 64-bit game id whose low 24 bits are the app id.
    return static_cast<std::uint32_t>(*value & 0xFFFFFFU);
}

// A directory variable as given; under Wine a host path is mapped onto Wine's drives.
std::filesystem::path configured_dir(const std::string& value) {
#ifdef _WIN32
    if (value.starts_with('/')) {
        if (std::optional<std::filesystem::path> mapped = platform::wine_host_path(value)) {
            return *mapped;
        }
    }
#endif
    return std::filesystem::path(value);
}

std::vector<std::filesystem::path> split_search_path(std::string_view value) {
#ifdef _WIN32
    constexpr char kSeparator = ';';
#else
    constexpr char kSeparator = ':';
#endif
    std::vector<std::filesystem::path> dirs;
    size_t start = 0;
    while (start <= value.size()) {
        size_t end = value.find(kSeparator, start);
        if (end == std::string_view::npos) {
            end = value.size();
        }
        if (end > start) {
            dirs.emplace_back(value.substr(start, end - start));
        }
        start = end + 1;
    }
    return dirs;
}

} // namespace

Config Config::from_environment() {
    Config config;
    const std::string& home = lucent::config::text("HOME");
    const std::string& appdata = lucent::config::text("APPDATA");
    const std::string& configured = lucent::config::text("FUMAROLE_CONFIG_DIR");
    if (!configured.empty()) {
        config.config_dir_ = configured_dir(configured);
    } else {
#ifdef _WIN32
        if (appdata.empty()) {
            throw std::runtime_error("APPDATA is not set");
        }
        config.config_dir_ = std::filesystem::path(appdata) / "fumarole";
#else
        if (home.empty()) {
            throw std::runtime_error("neither FUMAROLE_CONFIG_DIR nor HOME is set");
        }
        const std::string& xdg_config = lucent::config::text("XDG_CONFIG_HOME");
        config.config_dir_ = (xdg_config.empty() ? std::filesystem::path(home) / ".config"
                                                 : std::filesystem::path(xdg_config)) /
                             "fumarole";
#endif
    }

    const std::string& configured_data = lucent::config::text("FUMAROLE_DATA_DIR");
    if (!configured_data.empty()) {
        config.data_dir_ = configured_dir(configured_data);
    } else {
        lucent::platform::Environment environment;
        environment.home = home;
        environment.xdg_data_home = lucent::config::text("XDG_DATA_HOME");
        environment.appdata = appdata;
        environment.local_appdata = lucent::config::text("LOCALAPPDATA");
        std::optional<std::filesystem::path> data =
            lucent::platform::resolve_data_directory("fumarole", environment);
        if (!data) {
            throw std::runtime_error("no data directory here; set FUMAROLE_DATA_DIR");
        }
        config.data_dir_ = *data;
    }

    config.home_dir_ = home;
    const std::string& cache = lucent::config::text("XDG_CACHE_HOME");
    config.wine_cache_dir_ =
        (cache.empty() ? std::filesystem::path(home) / ".cache" : std::filesystem::path(cache)) /
        "wine";
    const std::string& scratch = lucent::config::text("FUMAROLE_SCRATCH");
    config.scratch_dir_ = scratch.empty() ? std::filesystem::current_path() / "scratch"
                                          : std::filesystem::path(scratch);

    config.app_id_ = parse_app_id(lucent::config::text("SteamAppId"));
    if (!config.app_id_) {
        config.app_id_ = parse_app_id(lucent::config::text("SteamGameId"));
    }

    config.app_install_dir_ = lucent::config::text(launch::kAppInstallDirVariable);
    config.app_build_id_ = static_cast<std::uint32_t>(
        parse_number(lucent::config::text(launch::kAppBuildIdVariable)).value_or(0));

    if (std::optional<std::filesystem::path> executable = lucent::platform::executable_path()) {
        config.windows_binaries_dir_ = executable->parent_path() / "windows";
#ifdef __APPLE__
        config.native_binaries_dir_ = executable->parent_path() / "macos";
#else
        config.native_binaries_dir_ = executable->parent_path() / "linux";
#endif
    }
    if (const std::string& windows = lucent::config::text("FUMAROLE_WINDOWS_DIR");
        !windows.empty()) {
        config.windows_binaries_dir_ = configured_dir(windows);
    }
    config.dll_overrides_ = lucent::config::text(launch::kDllOverridesVariable);
    config.nearby_ = lucent::config::text("FUMAROLE_NEARBY");
    config.launch_steps_ = lucent::config::text("FUMAROLE_LAUNCH_STEPS");
    config.prefix_gate_ = lucent::config::text("FUMAROLE_PREFIX_GATE");
    config.program_swaps_ = lucent::config::text("FUMAROLE_PROGRAM_SWAPS");
    config.search_path_ = split_search_path(lucent::config::text("PATH"));

#ifndef _WIN32
    config.user_name_ = lucent::config::text("USER");
    if (config.user_name_.empty()) {
        if (const passwd* entry = ::getpwuid(::getuid())) {
            config.user_name_ = entry->pw_name;
        }
    }
    if (!home.empty()) {
        const std::filesystem::path home_path(home);
        config.steam_roots_ = {
            home_path / ".local" / "share" / "Steam",
            home_path / ".steam" / "steam",
            home_path / ".var" / "app" / "com.valvesoftware.Steam" / ".local" / "share" / "Steam",
        };
    }
#endif
    return config;
}

} // namespace fumarole
