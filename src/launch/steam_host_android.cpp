#include "launch/steam_host.h"

#include <stdexcept>

namespace fumarole::launch {

namespace {

[[noreturn]] void refuse() {
    throw std::runtime_error("Android runs a game's Windows build only");
}

} // namespace

SteamHostSetup steam_host_setup(const std::filesystem::path& /*binaries_dir*/,
                                const std::filesystem::path& /*data_dir*/,
                                std::uint32_t /*app_id*/) {
    refuse();
}

int run_steam_host(const SteamHostRequest& /*request*/) {
    refuse();
}

std::filesystem::path game_executable(const std::filesystem::path& named) {
    return named;
}

} // namespace fumarole::launch
