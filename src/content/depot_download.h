#pragma once

#include "content/cdn.h"
#include "content/content_service.h"
#include "content/manifest.h"

#include <lucent/worker.h>

#include <cstdint>
#include <filesystem>
#include <functional>

namespace fumarole::content {

struct DownloadStats {
    std::size_t files = 0;
    std::size_t chunks_fetched = 0;
    std::size_t chunks_present = 0;
    std::uint64_t bytes_fetched = 0;
    std::uint64_t bytes_written = 0;
};

// Brings a directory to one depot manifest: directories and files are created at their manifest
// size, chunks already on disk with the right checksum are kept, the rest are fetched in parallel,
// decoded and written at their offsets; then flags (executable, read-only, symlinks) are applied.
// Running it again over an interrupted download resumes it.
class DepotDownload {
  public:
    // Called about once a second while chunks are fetched: bytes of the depot in place (kept
    // chunks included), the depot's size, and the fetch rate in bytes a second.
    using Progress = std::function<void(std::uint64_t done, std::uint64_t total, double rate)>;

    DepotDownload(const Manifest& manifest, const DepotKey& key, std::filesystem::path dir,
                  ServerPool& servers);

    // Called on the caller's thread about ten times a second while chunks are fetched; false ends
    // the download.
    using Meanwhile = std::function<bool()>;

    // Throws when `stop` or `meanwhile` ends it before every chunk is in place.
    DownloadStats run(unsigned workers, const Progress& progress = {}, lucent::StopToken stop = {},
                      const Meanwhile& meanwhile = {});

  private:
    struct Target {
        std::size_t file = 0;
        std::uint64_t offset = 0;
    };
    struct Job {
        const ChunkData* chunk = nullptr;
        std::vector<Target> targets;
    };

    void plan();
    void fetch(unsigned workers, const Progress& progress, lucent::StopToken stop,
               const Meanwhile& meanwhile);
    void write(const Job& job, std::span<const std::uint8_t> data) const;
    void apply_flags() const;

    const Manifest& manifest_;
    const DepotKey& key_;
    std::filesystem::path dir_;
    ServerPool& servers_;
    std::vector<std::filesystem::path> paths_;
    std::vector<Job> jobs_;
    DownloadStats stats_;
};

} // namespace fumarole::content
