#include "content/install_move.h"

#include "fs/folder_copy.h"

#include <lucent/log.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fumarole::content {

namespace {

// Bytes passed over a copy, each read once to write or find it and once to compare it.
class Meter {
  public:
    Meter(std::uint32_t app_id, std::uint64_t total, const ReportProgress& report)
        : app_id_(app_id), total_(total), report_(report) {
    }

    // `weight` is 2 for a file found in place, which passes only once.
    void pass(std::uint64_t bytes, unsigned weight) {
        passed_ += bytes * weight;
        const Clock::time_point now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - last_).count();
        if (!report_ || seconds < 1.0) {
            return;
        }
        const std::uint64_t done = std::min(passed_ / 2, total_);
        report_({.app_id = app_id_,
                 .bytes_done = done,
                 .bytes_total = total_,
                 .bytes_per_second = static_cast<double>(done - reported_) / seconds});
        reported_ = done;
        last_ = now;
    }

  private:
    using Clock = std::chrono::steady_clock;

    std::uint32_t app_id_;
    std::uint64_t total_;
    const ReportProgress& report_;
    std::uint64_t passed_ = 0;
    std::uint64_t reported_ = 0;
    Clock::time_point last_ = Clock::now();
};

std::uint64_t bytes_in(const std::vector<fs::FolderEntry>& entries) {
    std::uint64_t bytes = 0;
    for (const fs::FolderEntry& entry : entries) {
        bytes += entry.size;
    }
    return bytes;
}

bool inside(const std::filesystem::path& folder, const std::filesystem::path& outer) {
    const std::filesystem::path relative =
        std::filesystem::weakly_canonical(folder).lexically_relative(
            std::filesystem::weakly_canonical(outer));
    return !relative.empty() && *relative.begin() != "..";
}

} // namespace

InstallMove::InstallMove(const Installs& installs, ReportProgress progress)
    : installs_(installs), progress_(std::move(progress)) {
}

void InstallMove::check_target(const InstallRecord& record,
                               const std::filesystem::path& target) const {
    if (inside(target, record.path) || inside(record.path, target)) {
        throw std::runtime_error(target.string() + " and " + record.path.string() +
                                 " are inside one another");
    }
    InstallRecord there = record;
    there.path = target;
    installs_.libraries().check_folder(there, record.path);
    installs_.libraries().check_idle(record.app_id, target);
    for (const InstallRecord& other : installs_.all()) {
        const bool itself =
            other.app_id == record.app_id && other.platform.os == record.platform.os;
        if (!itself && (same_folder(other.path, target) || same_folder(other.path, record.path))) {
            throw std::runtime_error(other.path.string() + " is also the folder of " + other.name +
                                     " (app " + std::to_string(other.app_id) + ")");
        }
    }
    for (const SteamInstall& other : installs_.steam_only()) {
        if (other.app_id != record.app_id &&
            (same_folder(other.path, target) || same_folder(other.path, record.path))) {
            throw std::runtime_error(other.path.string() + " is also the folder of " + other.name +
                                     " (app " + std::to_string(other.app_id) + ")");
        }
    }
}

std::uint64_t InstallMove::copy(const InstallRecord& record, bool started) const {
    const std::filesystem::path& from = record.path;
    const std::filesystem::path& to = record.moving_to;
    const std::vector<fs::FolderEntry> entries = fs::list_folder(from);
    Meter meter(record.app_id, bytes_in(entries), progress_);
    const fs::BytesPassed comparing = [&meter](std::uint64_t bytes) {
        meter.pass(bytes, 2);
    };
    const fs::BytesPassed copying = [&meter](std::uint64_t bytes) {
        meter.pass(bytes, 1);
    };
    std::vector<const fs::FolderEntry*> missing;
    std::uint64_t wanted = 0;
    for (const fs::FolderEntry& entry : entries) {
        const bool there =
            std::filesystem::exists(std::filesystem::symlink_status(to / entry.path));
        if (there && fs::same_entry(from, to, entry, comparing)) {
            continue;
        }
        if (there && !started) {
            throw std::runtime_error((to / entry.path).string() + " differs from the one in " +
                                     from.string() + "; nothing was changed");
        }
        missing.push_back(&entry);
        wanted += entry.size;
    }
    std::filesystem::create_directories(to);
    if (const std::uint64_t free = std::filesystem::space(to).available; free < wanted) {
        throw std::runtime_error(to.string() + " needs " + std::to_string(wanted) +
                                 " bytes and its drive has " + std::to_string(free) + " free");
    }
    if (!started) {
        installs_.store().save(record);
    }
    for (const fs::FolderEntry* entry : missing) {
        fs::copy_entry(from, to, *entry, copying);
    }
    if (fs::list_folder(from) != entries) {
        throw std::runtime_error(
            from.string() + " changed while it was copied (is the game running?); close it and "
                            "run the move again");
    }
    return wanted;
}

void InstallMove::drop_old(InstallRecord& record) const {
    if (record.moved_from.empty()) {
        return;
    }
    if (!fs::remove_copied(record.moved_from, record.path)) {
        lucent::warn("move", "app {}: {} keeps files the move did not copy", record.app_id,
                     record.moved_from.string());
    }
    record.moved_from.clear();
    installs_.store().save(record);
}

MoveReport InstallMove::to_library(InstallRecord record,
                                   const std::filesystem::path& library) const {
    const InstallStore& store = installs_.store();
    const SteamLibraries& libraries = installs_.libraries();
    const auto lock = store.lock(record.app_id);
    const auto start = std::chrono::steady_clock::now();
    if (!record.complete) {
        throw std::runtime_error("app " + std::to_string(record.app_id) +
                                 " did not finish installing; finish it before moving it");
    }
    libraries.check_idle(record.app_id, record.path);
    drop_old(record);
    const std::filesystem::path target = libraries.folder_in(libraries.resolve(library), record);
    MoveReport report;
    if (!same_folder(record.path, target)) {
        check_target(record, target);
        std::filesystem::create_directories(target.parent_path());
        const bool started = same_folder(record.moving_to, target);
        if (!started && !record.moving_to.empty()) {
            // An earlier move to somewhere else, given up.
            fs::remove_copied(record.moving_to, record.path);
        }
        record.moving_to = target;
        std::error_code across_drives = std::make_error_code(std::errc::file_exists);
        if (!record.in_steam()) {
            record.steam_state = libraries.state_at(record.app_id, target);
        }
        if (!std::filesystem::exists(target) && fs::same_drive(record.path, target.parent_path())) {
            store.save(record);
            libraries.withdraw(record.app_id, record.path);
            std::filesystem::rename(record.path, target, across_drives);
        }
        if (across_drives) {
            lucent::info("move", "app {}: copying {} to {}", record.app_id, record.path.string(),
                         target.string());
            report.bytes_copied = copy(record, started);
            // Steam may have been started meanwhile.
            libraries.check_idle(record.app_id, record.path);
            libraries.check_idle(record.app_id, target);
            record.moved_from = record.path;
        }
        libraries.withdraw(record.app_id, record.path);
    }
    record.path = target;
    record.moving_to.clear();
    report.steam = libraries.publish(record, installs_.install_scripts(record));
    store.save(record);
    drop_old(record);
    lucent::info("move", "app {}: the {} build is in {}", record.app_id, record.platform.os,
                 record.path.string());
    report.seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    report.record = std::move(record);
    return report;
}

} // namespace fumarole::content
