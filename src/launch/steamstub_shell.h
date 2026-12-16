#pragma once

#include "content/install_store.h"

#include <cstdint>
#include <filesystem>
#include <optional>

// SteamStub strong-mode games verify that the steamclient loaded in their process is Valve's own
// signed binary before creating a steam pipe. fumarole passes the check by loading Valve's genuine
// signed steamclient (from appid 1007) and injecting its own steamclient to answer through it
// (docs/plans/steamstub-signed-shell.md, docs/issues/steamstub-load-error-3.md). This owns which
// games need that and where the genuine steamclient lives.
namespace fumarole::launch {

// Valve's "Steamworks SDK Redist": the signed steamclient trio (steamclient(64).dll,
// tier0_s(64).dll, vstdlib_s(64).dll), installed through the ordinary depot downloader.
inline constexpr std::uint32_t kSteamworksRedistAppId = 1007;

// Whether the game at `exe_path` is a 64-bit SteamStub-wrapped program, which needs the signed
// steamclient shell. 32-bit stub games are not handled yet.
bool needs_signed_steamclient(const std::filesystem::path& exe_path);

// The installed genuine steamclient directory (appid 1007's install), if its signed steamclient
// trio is present; otherwise nullopt, so the caller installs it.
std::optional<std::filesystem::path>
genuine_steamclient_dir(const content::InstallStore& store);

} // namespace fumarole::launch
