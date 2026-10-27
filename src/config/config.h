#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>

namespace fumarole {

// The one reader of the environment; everything else takes a Config.
class Config {
  public:
    static Config from_environment();

    const std::filesystem::path& config_dir() const {
        return config_dir_;
    }
    const std::filesystem::path& scratch_dir() const {
        return scratch_dir_;
    }
    // App id the hosting game was launched for (SteamAppId, else SteamGameId).
    std::optional<std::uint32_t> app_id() const {
        return app_id_;
    }

  private:
    std::filesystem::path config_dir_;
    std::filesystem::path scratch_dir_;
    std::optional<std::uint32_t> app_id_;
};

} // namespace fumarole
