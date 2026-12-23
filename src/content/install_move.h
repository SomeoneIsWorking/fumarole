#pragma once

#include "content/install_progress.h"
#include "content/install_store.h"
#include "content/installs.h"

#include <cstdint>
#include <filesystem>

namespace fumarole::content {

struct MoveReport {
    InstallRecord record;
    SteamView steam = SteamView::None;
    std::uint64_t bytes_copied = 0;
    double seconds = 0;
};

// `fumarole move`: takes a finished install to another library. Across drives every file is copied
// and compared, the record and Steam's manifest are pointed at the copy, and only then is the old
// folder removed. The record names both folders meanwhile, so a move stopped anywhere leaves one
// whole install and the same command finishes it.
class InstallMove {
  public:
    explicit InstallMove(const Installs& installs, ReportProgress progress = {});

    // `record` has its Steam facts. A folder already there is taken as the copy only when nothing
    // in it differs from the install.
    MoveReport to_library(InstallRecord record, const std::filesystem::path& library) const;

  private:
    // Throws when the target is not this install's to fill.
    void check_target(const InstallRecord& record, const std::filesystem::path& target) const;
    // Makes `record.moving_to` a whole copy of `record.path`; the bytes copied.
    std::uint64_t copy(const InstallRecord& record, bool started) const;
    // Removes the old copy a finished move left.
    void drop_old(InstallRecord& record) const;

    const Installs& installs_;
    ReportProgress progress_;
};

} // namespace fumarole::content
