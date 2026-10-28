#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace fumarole {

// The one reader of the environment; everything else takes a Config.
class Config {
  public:
    static Config from_environment();

    // FUMAROLE_CONFIG_DIR (a host path under Wine), else $XDG_CONFIG_HOME/fumarole (POSIX) or
    // %APPDATA%\fumarole (Windows). Holds the stored account.
    const std::filesystem::path& config_dir() const {
        return config_dir_;
    }
    // Application data: install records, saved manifests, default install root.
    const std::filesystem::path& data_dir() const {
        return data_dir_;
    }
    const std::filesystem::path& scratch_dir() const {
        return scratch_dir_;
    }
    // App id the hosting game was launched for (SteamAppId, else SteamGameId).
    std::optional<std::uint32_t> app_id() const {
        return app_id_;
    }
    // Candidate desktop Steam client roots on this machine, most preferred first; none on Windows.
    const std::vector<std::filesystem::path>& steam_roots() const {
        return steam_roots_;
    }

  private:
    std::filesystem::path config_dir_;
    std::filesystem::path data_dir_;
    std::filesystem::path scratch_dir_;
    std::optional<std::uint32_t> app_id_;
    std::vector<std::filesystem::path> steam_roots_;
};

} // namespace fumarole
