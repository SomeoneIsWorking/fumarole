#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fumarole::account {

// One app's info as Steam names it: the SHA-1 of its text and its size with the closing NUL.
struct AppInfoVersion {
    std::uint32_t app_id = 0;
    std::string sha;
    std::uint32_t size = 0;
};

// App info texts by their checksum: kept in a directory between runs, else from Steam's web host.
// Steam's CM may name an app's version and leave the text out, for a whole library at once.
class AppInfoStore {
  public:
    static constexpr std::string_view kSteamHost = "https://clientconfig.akamai.steamstatic.com";

    explicit AppInfoStore(std::filesystem::path dir, std::string host = std::string(kSteamHost));

    std::optional<std::string> kept(const AppInfoVersion& version) const;
    // Kept only when it is that version's; a text for a denied token may differ from its checksum.
    void keep(const AppInfoVersion& version, std::string_view text) const;
    // The texts the host has, several fetched at once and kept; one it has not is absent. Throws
    // when the host could not be asked for all of them, so a list is never quietly short.
    std::map<std::uint32_t, std::string> fetch(std::span<const AppInfoVersion> versions) const;

  private:
    std::filesystem::path file_of(std::uint32_t app_id) const;

    std::filesystem::path dir_;
    std::string host_;
};

} // namespace fumarole::account
