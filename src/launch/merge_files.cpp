#include "launch/merge_files.h"

#include "launch/wine_launch.h"

#include <lucent/log.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace fumarole::launch {

namespace fs = std::filesystem;

namespace {

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool same_bytes(const fs::path& a, const fs::path& b) {
    return fs::file_size(a) == fs::file_size(b) && read_text(a) == read_text(b);
}

bool is_own_folder(const fs::path& folder) {
    std::error_code error;
    return fs::is_directory(folder, error) && !fs::is_symlink(folder, error);
}

std::vector<fs::path> files_under(const fs::path& folder) {
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(folder);
         it != fs::recursive_directory_iterator(); ++it) {
        if (it->is_symlink()) {
            it.disable_recursion_pending();
        } else if (it->is_regular_file()) {
            files.push_back(it->path());
        }
    }
    return files;
}

// A name beside `file` that nothing has.
fs::path older_name(const fs::path& file, std::string_view origin) {
    const std::string wanted = file.string() + ".older-" + std::string(origin);
    fs::path name = wanted;
    for (int number = 2; fs::exists(fs::symlink_status(name)); ++number) {
        name = wanted + "-" + std::to_string(number);
    }
    return name;
}

// A copy of `file` with its time, beside `target`.
fs::path copy_beside(const fs::path& file, const fs::path& target) {
    fs::path partial = target.string() + ".part";
    fs::copy_file(file, partial, fs::copy_options::overwrite_existing);
    fs::last_write_time(partial, fs::last_write_time(file));
    return partial;
}

void copy_if_newer(const fs::path& file, const fs::path& folder, std::string_view origin) {
    const fs::path target = resolve_install_path(folder, file.filename().string());
    try {
        const bool there = fs::exists(target);
        if (there && (fs::last_write_time(file) <= fs::last_write_time(target) ||
                      same_bytes(file, target))) {
            return;
        }
        const fs::path partial = copy_beside(file, target);
        if (there) {
            fs::rename(target, older_name(target, origin));
        }
        fs::rename(partial, target);
        lucent::info("prefix", "{} copied to {}", file.string(), target.string());
    } catch (const fs::filesystem_error& failure) {
        lucent::warn("prefix", "{} not copied: {}", file.string(), failure.what());
    }
}

} // namespace

void merge_files(const fs::path& from, const fs::path& to, std::string_view origin) {
    if (!is_own_folder(from)) {
        return;
    }
    std::size_t moved = 0;
    std::size_t kept_older = 0;
    for (const fs::path& file : files_under(from)) {
        const fs::path target = resolve_install_path(to, fs::relative(file, from).string());
        fs::create_directories(target.parent_path());
        if (!fs::exists(target)) {
            fs::rename(file, target);
            ++moved;
            continue;
        }
        if (same_bytes(file, target)) {
            continue;
        }
        const fs::path older = older_name(target, origin);
        if (fs::last_write_time(file) > fs::last_write_time(target)) {
            fs::rename(target, older);
            fs::rename(file, target);
        } else {
            fs::rename(file, older);
        }
        lucent::warn("prefix", "{} differs between prefixes; the newer stays, the older is {}",
                     target.string(), older.filename().string());
        ++kept_older;
    }
    if (moved + kept_older > 0) {
        lucent::info("prefix", "{}: {} files moved to {}, {} older copies kept", from.string(),
                     moved, to.string(), kept_older);
    }
}

void copy_newer_files(const fs::path& outside, const fs::path& inside, std::string_view origin) {
    std::error_code error;
    if (!fs::is_directory(outside, error) || !is_own_folder(inside) ||
        fs::equivalent(outside, inside)) {
        return;
    }
    std::set<fs::path> folders;
    for (const fs::path& file : files_under(inside)) {
        if (file.parent_path() != inside) {
            folders.insert(fs::relative(file.parent_path(), inside));
        }
    }
    for (const fs::path& folder : folders) {
        const fs::path source = resolve_install_path(outside, folder.string());
        // The player's own folders may be closed to programs, as macOS closes them until asked.
        for (fs::directory_iterator it(source, error); !error && it != fs::directory_iterator();
             it.increment(error)) {
            if (it->is_regular_file(error)) {
                copy_if_newer(it->path(), inside / folder, origin);
            }
        }
        if (error && error != std::errc::no_such_file_or_directory) {
            lucent::warn("prefix", "cannot read {}: {}", source.string(), error.message());
        }
    }
}

} // namespace fumarole::launch
