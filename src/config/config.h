#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fumarole {

// The one reader of the environment; everything else takes a Config.
class Config {
  public:
    static Config from_environment();

    // FUMAROLE_CONFIG_DIR (a host path under Wine), else $XDG_CONFIG_HOME/fumarole (POSIX) or
    // %APPDATA%\fumarole (Windows). Holds the stored account and the
    // chosen library.
    const std::filesystem::path& config_dir() const {
        return config_dir_;
    }
    // Application data: install records, saved manifests, default install root, per-app user
    // data and cloud files. FUMAROLE_DATA_DIR (a host path under Wine), else the platform's;
    // Android has none, so there it must be given.
    const std::filesystem::path& data_dir() const {
        return data_dir_;
    }
    // The user's home (HOME); empty when unset.
    const std::filesystem::path& home_dir() const {
        return home_dir_;
    }
    const std::filesystem::path& scratch_dir() const {
        return scratch_dir_;
    }
    // App id the hosting game was launched for (SteamAppId, else SteamGameId).
    std::optional<std::uint32_t> app_id() const {
        return app_id_;
    }
    // The hosted game's install directory as the game sees it, and its build id; empty and 0 when
    // the launch did not say.
    const std::string& app_install_dir() const {
        return app_install_dir_;
    }
    std::uint32_t app_build_id() const {
        return app_build_id_;
    }
    // Candidate desktop Steam client roots on this machine, most preferred first; none on Windows.
    const std::vector<std::filesystem::path>& steam_roots() const {
        return steam_roots_;
    }
    // The file naming the Steam library new installs go to (`fumarole libraries --default`).
    std::filesystem::path library_choice() const {
        return config_dir_ / "library";
    }
    // fumarole's Windows binaries (steamclient DLLs, fumarole-launch.exe): FUMAROLE_WINDOWS_DIR,
    // else `windows/` beside the running executable.
    const std::filesystem::path& windows_binaries_dir() const {
        return windows_binaries_dir_;
    }
    // fumarole's steamclient for this OS's own game builds, beside the running executable:
    // `macos/` (steamclient.dylib) or `linux/` (`linux64/` and `linux32/` steamclient.so).
    const std::filesystem::path& native_binaries_dir() const {
        return native_binaries_dir_;
    }
    // The login name (USER, else the password database); Wine names the prefix's Windows user
    // after it. Empty on Windows.
    const std::string& user_name() const {
        return user_name_;
    }
    // The caller's WINEDLLOVERRIDES, which a launch adds to.
    const std::string& dll_overrides() const {
        return dll_overrides_;
    }
    // FUMAROLE_LAUNCH_STEPS: the file a launch adds its --progress lines to, for a front end that
    // does not read its output. Empty for none.
    std::filesystem::path launch_steps() const {
        return launch_steps_;
    }
    // FUMAROLE_PREFIX_GATE: the file that says when the prefix's session is up, for a launch
    // started beside it (`launch::SessionGate`). Empty for none.
    std::filesystem::path prefix_gate() const {
        return prefix_gate_;
    }
    // FUMAROLE_NEARBY: the URL of a copy of the game being installed that is within reach, such as
    // a paired openSU's; empty for none.
    const std::string& nearby() const {
        return nearby_;
    }
    // FUMAROLE_PROGRAM_SWAPS: the launchers a launch passes over (`launch::program_swaps`).
    const std::string& program_swaps() const {
        return program_swaps_;
    }
    // Where Wine keeps the Mono and Gecko installers it downloaded.
    const std::filesystem::path& wine_cache_dir() const {
        return wine_cache_dir_;
    }
    // PATH's directories, in order.
    const std::vector<std::filesystem::path>& search_path() const {
        return search_path_;
    }

  private:
    std::filesystem::path config_dir_;
    std::filesystem::path data_dir_;
    std::filesystem::path home_dir_;
    std::filesystem::path scratch_dir_;
    std::optional<std::uint32_t> app_id_;
    std::string app_install_dir_;
    std::uint32_t app_build_id_ = 0;
    std::vector<std::filesystem::path> steam_roots_;
    std::filesystem::path windows_binaries_dir_;
    std::filesystem::path native_binaries_dir_;
    std::vector<std::filesystem::path> search_path_;
    std::string nearby_;
    std::string launch_steps_;
    std::string prefix_gate_;
    std::string program_swaps_;
    std::string user_name_;
    std::string dll_overrides_;
    std::filesystem::path wine_cache_dir_;
};

} // namespace fumarole
