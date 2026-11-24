#include "content/depot_download.h"

#include "content/chunk.h"
#include "fs/relative_path.h"

#include <lucent/log.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <fstream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace fumarole::content {

namespace {

// Progress goes to the caller each tick and to the log every kLogEveryTicks ticks (5 s).
constexpr auto kProgressTick = std::chrono::seconds(1);
constexpr unsigned kLogEveryTicks = 5;
constexpr double kMegabyte = 1024.0 * 1024.0;

class File {
  public:
    File(const std::filesystem::path& path, int flags) : fd_(::open(path.c_str(), flags, 0644)) {
        if (fd_ < 0) {
            throw std::runtime_error("cannot open " + path.string() + ": " + std::strerror(errno));
        }
    }
    ~File() {
        ::close(fd_);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    void resize(std::uint64_t size, const std::filesystem::path& path) const {
        if (::ftruncate(fd_, static_cast<off_t>(size)) != 0) {
            throw std::runtime_error("cannot size " + path.string() + ": " + std::strerror(errno));
        }
    }
    bool read_exact(std::span<std::uint8_t> out, std::uint64_t offset) const {
        size_t done = 0;
        while (done < out.size()) {
            ssize_t n = ::pread(fd_, out.data() + done, out.size() - done,
                                static_cast<off_t>(offset + done));
            if (n <= 0) {
                return false;
            }
            done += static_cast<size_t>(n);
        }
        return true;
    }
    void write_exact(std::span<const std::uint8_t> data, std::uint64_t offset,
                     const std::filesystem::path& path) const {
        size_t done = 0;
        while (done < data.size()) {
            ssize_t n = ::pwrite(fd_, data.data() + done, data.size() - done,
                                 static_cast<off_t>(offset + done));
            if (n < 0) {
                throw std::runtime_error("cannot write " + path.string() + ": " +
                                         std::strerror(errno));
            }
            done += static_cast<size_t>(n);
        }
    }

  private:
    int fd_;
};

// Whether a file's first bytes are a program's: Mach-O (thin or universal), ELF, or a `#!` script.
// Mac depots leave their binaries' executable flag clear (Snakebird's game binary and
// libsteam_api.dylib), so this is how a native game's files become runnable.
bool looks_executable(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<unsigned char, 4> head{};
    if (!in.read(reinterpret_cast<char*>(head.data()), head.size())) {
        return false;
    }
    const std::uint32_t big = (std::uint32_t{head[0]} << 24) | (std::uint32_t{head[1]} << 16) |
                              (std::uint32_t{head[2]} << 8) | head[3];
    constexpr std::array<std::uint32_t, 7> kMagics = {0xFEEDFACE, 0xFEEDFACF, 0xCEFAEDFE,
                                                      0xCFFAEDFE, // Mach-O 32/64, either byte order
                                                      0xCAFEBABE, 0xCAFEBABF, // universal Mach-O
                                                      0x7F454C46};            // ELF
    return std::ranges::find(kMagics, big) != kMagics.end() || (head[0] == '#' && head[1] == '!');
}

std::string link_target(std::string_view target) {
    std::string out(target);
    std::ranges::replace(out, '\\', '/');
    return out;
}

} // namespace

DepotDownload::DepotDownload(const Manifest& manifest, const DepotKey& key,
                             std::filesystem::path dir, ServerPool& servers)
    : manifest_(manifest), key_(key), dir_(std::move(dir)), servers_(servers) {
}

DownloadStats DepotDownload::run(unsigned workers, const Progress& progress) {
    plan();
    fetch(workers, progress);
    apply_flags();
    return stats_;
}

void DepotDownload::plan() {
    std::map<std::string, Job> by_chunk;
    std::vector<std::uint8_t> buffer;
    paths_.clear();
    for (const FileMapping& file : manifest_.files()) {
        std::size_t index = paths_.size();
        paths_.push_back(dir_ / fs::relative_path(file.filename()));
        const std::filesystem::path& path = paths_.back();
        if ((file.flags() & kFileFlagDirectory) != 0) {
            std::filesystem::create_directories(path);
            continue;
        }
        std::filesystem::create_directories(path.parent_path());
        if ((file.flags() & kFileFlagSymlink) != 0) {
            continue;
        }
        ++stats_.files;
        bool existed = std::filesystem::is_regular_file(std::filesystem::symlink_status(path));
        std::uint64_t existing = existed ? std::filesystem::file_size(path) : 0;
        if (existed) {
            std::filesystem::permissions(path, std::filesystem::perms::owner_write,
                                         std::filesystem::perm_options::add);
        }
        File handle(path, O_RDWR | O_CREAT | O_CLOEXEC);
        if (existing != file.size()) {
            handle.resize(file.size(), path);
        }
        for (const ChunkData& chunk : file.chunks()) {
            if (existed && chunk.offset() + chunk.cb_original() <= existing) {
                buffer.resize(chunk.cb_original());
                if (handle.read_exact(buffer, chunk.offset()) &&
                    chunk_checksum(buffer) == chunk.crc()) {
                    ++stats_.chunks_present;
                    continue;
                }
            }
            Job& job = by_chunk[chunk.sha()];
            job.chunk = &chunk;
            job.targets.push_back({index, chunk.offset()});
        }
    }
    jobs_.clear();
    jobs_.reserve(by_chunk.size());
    for (auto& [sha, job] : by_chunk) {
        jobs_.push_back(std::move(job));
    }
    lucent::info("content", "depot {}: {} files, {} chunks to fetch, {} already on disk",
                 manifest_.depot_id(), stats_.files, jobs_.size(), stats_.chunks_present);
}

void DepotDownload::write(const Job& job, std::span<const std::uint8_t> data) const {
    for (const Target& target : job.targets) {
        const std::filesystem::path& path = paths_[target.file];
        File handle(path, O_WRONLY | O_CLOEXEC);
        handle.write_exact(data, target.offset, path);
    }
}

void DepotDownload::fetch(unsigned workers, const Progress& progress) {
    std::uint64_t total = 0;
    for (const Job& job : jobs_) {
        total += job.chunk->cb_original() * job.targets.size();
    }
    std::atomic<std::size_t> next{0};
    std::atomic<bool> failed{false};
    std::atomic<std::uint64_t> fetched{0};
    std::atomic<std::uint64_t> written{0};
    std::mutex mutex;
    std::condition_variable finished_cv;
    unsigned finished = 0;
    std::exception_ptr error;

    auto worker = [&] {
        try {
            CdnClient cdn(servers_);
            while (!failed) {
                std::size_t index = next++;
                if (index >= jobs_.size()) {
                    break;
                }
                const Job& job = jobs_[index];
                std::string body = cdn.chunk(manifest_.depot_id(), *job.chunk);
                std::vector<std::uint8_t> data = decode_chunk(
                    std::span(reinterpret_cast<const std::uint8_t*>(body.data()), body.size()),
                    key_, *job.chunk);
                write(job, data);
                fetched += body.size();
                written += data.size() * job.targets.size();
            }
        } catch (const std::exception&) {
            std::lock_guard lock(mutex);
            if (!error) {
                error = std::current_exception();
            }
            failed = true;
        }
        std::lock_guard lock(mutex);
        ++finished;
        finished_cv.notify_all();
    };

    unsigned count = std::max(1U, std::min<unsigned>(workers, jobs_.size()));
    auto start = std::chrono::steady_clock::now();
    std::vector<std::thread> threads;
    threads.reserve(count);
    for (unsigned i = 0; i < count && !jobs_.empty(); ++i) {
        threads.emplace_back(worker);
    }
    // What the depot already has on disk, kept from an earlier run.
    const std::uint64_t depot_size = manifest_.original_size();
    const std::uint64_t kept = depot_size > total ? depot_size - total : 0;
    {
        std::unique_lock lock(mutex);
        unsigned ticks = 0;
        while (finished < threads.size()) {
            if (!finished_cv.wait_for(lock, kProgressTick, [&] {
                    return finished == threads.size();
                })) {
                double seconds =
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                double rate = static_cast<double>(fetched) / seconds;
                if (progress) {
                    progress(kept + written, depot_size, rate);
                }
                if (++ticks % kLogEveryTicks == 0) {
                    lucent::info("content", "depot {}: {:.0f} of {:.0f} MiB, {:.1f} MiB/s fetched",
                                 manifest_.depot_id(), static_cast<double>(written) / kMegabyte,
                                 static_cast<double>(total) / kMegabyte, rate / kMegabyte);
                }
            }
        }
    }
    if (progress) {
        progress(depot_size, depot_size, 0);
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    if (error) {
        std::rethrow_exception(error);
    }
    stats_.chunks_fetched = jobs_.size();
    stats_.bytes_fetched = fetched;
    stats_.bytes_written = written;
}

void DepotDownload::apply_flags() const {
    namespace stdfs = std::filesystem;
    for (std::size_t i = 0; i < paths_.size(); ++i) {
        const FileMapping& file = manifest_.files().Get(static_cast<int>(i));
        const stdfs::path& path = paths_[i];
        if ((file.flags() & kFileFlagDirectory) != 0) {
            continue;
        }
        if ((file.flags() & kFileFlagSymlink) != 0) {
            stdfs::remove(path);
            stdfs::create_symlink(link_target(file.linktarget()), path);
            continue;
        }
        stdfs::perms mode =
            stdfs::perms::owner_read | stdfs::perms::group_read | stdfs::perms::others_read;
        if ((file.flags() & kFileFlagReadOnly) == 0) {
            mode |= stdfs::perms::owner_write;
        }
        if ((file.flags() & kFileFlagExecutable) != 0 || looks_executable(path)) {
            mode |= stdfs::perms::owner_exec | stdfs::perms::group_exec | stdfs::perms::others_exec;
        }
        stdfs::permissions(path, mode, stdfs::perm_options::replace);
    }
}

} // namespace fumarole::content
