#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>

namespace fumarole::launch {

// One file of Valve's Steam client inside the package it is published in: a ZIP, of which only the
// file's own compressed bytes are fetched.
struct ValveFile {
    const char* name;
    std::uint64_t offset;
    std::uint64_t packed;
    std::uint64_t size;
    const char* sha256;
};

// Valve's own Steam client library and the service library of the same version, which make a game's
// program (docs/launch.md, Programs Steam makes). They come from Valve's public update server to
// the player's device, unchanged; fumarole ships none of them.
class ValveClient {
  public:
    // `size` bytes of the package from `offset`.
    using FetchRange = std::function<std::string(std::uint64_t offset, std::uint64_t size)>;
    using Progress = std::function<void(std::uint64_t done, std::uint64_t total)>;

    // The pinned set, kept in `dir`.
    explicit ValveClient(std::filesystem::path dir);
    ValveClient(std::filesystem::path dir, std::span<const ValveFile> files, FetchRange fetch);

    // What `fetch` would download now.
    std::uint64_t missing_bytes() const;
    // Brings the folder to the whole set, each file checked against its checksum. Throws when the
    // server no longer has the package or sends other bytes.
    void fetch(const Progress& progress) const;
    // Copies the set into `folder`, which the library fills with its own files while it runs.
    void copy_to(const std::filesystem::path& folder) const;

  private:
    bool holds(const ValveFile& file) const;

    std::filesystem::path dir_;
    std::span<const ValveFile> files_;
    FetchRange fetch_;
};

} // namespace fumarole::launch
