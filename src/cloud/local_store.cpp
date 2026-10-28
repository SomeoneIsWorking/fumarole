#include "cloud/local_store.h"

#include "fs/atomic_file.h"
#include "fs/relative_path.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fumarole::cloud {

LocalStore::LocalStore(std::filesystem::path remote_dir) : dir_(std::move(remote_dir)) {
}

std::optional<std::filesystem::path> LocalStore::path_of(std::string_view name) const {
    try {
        std::filesystem::path relative = fs::relative_path(name);
        if (relative.begin()->string().starts_with('%')) {
            return std::nullopt;
        }
        return dir_ / relative;
    } catch (const std::runtime_error&) {
        return std::nullopt;
    }
}

bool LocalStore::write(std::string_view name, std::string_view bytes) {
    std::optional<std::filesystem::path> path = path_of(name);
    if (!path) {
        return false;
    }
    std::lock_guard lock(mutex_);
    std::filesystem::create_directories(path->parent_path());
    fs::write_file_atomically(*path, bytes, fs::kPrivateFile);
    forgotten_.erase(std::string(name));
    changed_.insert(std::string(name));
    return true;
}

std::optional<std::string> LocalStore::read(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    if (!path) {
        return std::nullopt;
    }
    std::lock_guard lock(mutex_);
    std::ifstream in(*path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool LocalStore::exists(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    std::lock_guard lock(mutex_);
    return path && std::filesystem::is_regular_file(*path);
}

std::optional<std::uint64_t> LocalStore::size(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    std::lock_guard lock(mutex_);
    std::error_code error;
    if (!path || !std::filesystem::is_regular_file(*path, error)) {
        return std::nullopt;
    }
    return std::filesystem::file_size(*path);
}

std::int64_t LocalStore::timestamp(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    std::lock_guard lock(mutex_);
    std::error_code error;
    if (!path || !std::filesystem::is_regular_file(*path, error)) {
        return 0;
    }
    // Through the clocks' current offset: clock_cast would pull in the CRT's leap-second tables.
    auto written = std::chrono::system_clock::now() +
                   std::chrono::duration_cast<std::chrono::system_clock::duration>(
                       std::filesystem::last_write_time(*path) -
                       std::filesystem::file_time_type::clock::now());
    return std::chrono::duration_cast<std::chrono::seconds>(written.time_since_epoch()).count();
}

bool LocalStore::remove(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    if (!path) {
        return false;
    }
    std::lock_guard lock(mutex_);
    std::error_code error;
    bool removed = std::filesystem::remove(*path, error);
    if (removed) {
        changed_.insert(std::string(name));
    }
    return removed;
}

bool LocalStore::forget(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    std::lock_guard lock(mutex_);
    if (!path || !std::filesystem::is_regular_file(*path)) {
        return false;
    }
    forgotten_.insert(std::string(name));
    return true;
}

bool LocalStore::persisted(std::string_view name) {
    std::optional<std::filesystem::path> path = path_of(name);
    std::lock_guard lock(mutex_);
    return path && std::filesystem::is_regular_file(*path) && !forgotten_.contains(name);
}

std::vector<StoredFile> LocalStore::files() {
    std::lock_guard lock(mutex_);
    std::vector<StoredFile> out;
    std::error_code error;
    if (!std::filesystem::is_directory(dir_, error)) {
        return out;
    }
    for (auto it = std::filesystem::recursive_directory_iterator(dir_);
         it != std::filesystem::recursive_directory_iterator(); ++it) {
        std::filesystem::path relative = it->path().lexically_relative(dir_);
        if (relative.begin()->string().starts_with('%')) {
            it.disable_recursion_pending();
            continue;
        }
        if (it->is_regular_file()) {
            out.push_back({relative.generic_string(), it->file_size()});
        }
    }
    return out;
}

std::uint64_t LocalStore::used_bytes() {
    std::uint64_t used = 0;
    for (const StoredFile& file : files()) {
        used += file.size;
    }
    return used;
}

std::set<std::string> LocalStore::changed() {
    std::lock_guard lock(mutex_);
    return changed_;
}

} // namespace fumarole::cloud
