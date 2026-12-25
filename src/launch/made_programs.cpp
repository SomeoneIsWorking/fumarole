#include "launch/made_programs.h"

#include "crypto/hex.h"
#include "crypto/sha1.h"
#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "kv/key_values.h"
#include "launch/launcher_contract.h"
#include "launch/pe_image.h"
#include "launch/program_not_made.h"
#include "launch/wine_launch.h"

#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <utility>

namespace fumarole::launch {

namespace {

constexpr const char* kMadeResource = "STEAM_MINSTANCE";
constexpr const char* kStoreFile = "programs.vdf";
constexpr const char* kFolders = "folders";
// Files written beside a program at its start, which a link would write into the install: what such
// a game leaves for the Steam client, named after its process id, and DXVK's shader cache.
constexpr std::array<std::string_view, 2> kOwnSuffixes = {".STEAMSTART", ".dxvk-cache"};

std::filesystem::path app_folder(const std::filesystem::path& data_dir, std::uint32_t app_id) {
    return std::filesystem::absolute(data_dir) / "made-programs" / std::to_string(app_id);
}

// What a made program checks: the file index, which Wine takes from the host's inode, of the
// Windows folder, its system folder and the folders in Steam's own. Each check is somewhere else in
// the game, so every folder it could be is noted, by its path on C:.
std::map<std::string, std::uint64_t> checked_folders(const std::filesystem::path& prefix) {
    namespace stdfs = std::filesystem;
    const stdfs::path drive = prefix / "drive_c";
    const stdfs::path steam = staged_folder(prefix) / kSteamFolderName;
    std::vector<stdfs::path> paths{drive / "windows", drive / "windows" / "system32",
                                   drive / "windows" / "syswow64", steam};
    std::error_code missing;
    for (const auto& entry : stdfs::directory_iterator(steam, missing)) {
        paths.push_back(entry.path());
    }
    std::map<std::string, std::uint64_t> folders;
    for (const stdfs::path& path : paths) {
        struct stat found{};
        if (::stat(path.c_str(), &found) == 0 && S_ISDIR(found.st_mode)) {
            folders.emplace(path.lexically_relative(drive).generic_string(), found.st_ino);
        }
    }
    return folders;
}

std::string file_sha1(const std::filesystem::path& path) {
    return std::filesystem::is_regular_file(path) ? crypto::to_hex(crypto::sha1_file(path))
                                                  : std::string();
}

// Whether `folder`, relative to the install, holds one of `names` at any depth.
bool leads_to_one(const std::vector<std::string>& names, const std::string& folder) {
    return std::ranges::any_of(names, [&folder](const std::string& name) {
        return name.starts_with(folder + "/");
    });
}

// Makes `view` mirror `install`: a folder on the way to one of `names` is a folder of its own, and
// everything else but `names` a link.
void mirror(const std::filesystem::path& install, const std::filesystem::path& view,
            const std::filesystem::path& relative, const std::vector<std::string>& names) {
    namespace stdfs = std::filesystem;
    stdfs::create_directories(view / relative);
    std::vector<stdfs::path> stale;
    for (const auto& entry : stdfs::directory_iterator(view / relative)) {
        if (entry.is_symlink() &&
            !stdfs::exists(stdfs::symlink_status(install / relative / entry.path().filename()))) {
            stale.push_back(entry.path());
        }
    }
    for (const stdfs::path& link : stale) {
        stdfs::remove(link);
    }
    for (const auto& entry : stdfs::directory_iterator(install / relative)) {
        const stdfs::path name = relative / entry.path().filename();
        const std::string text = name.generic_string();
        if (std::ranges::any_of(kOwnSuffixes,
                                [&text](std::string_view suffix) {
                                    return text.ends_with(suffix);
                                }) ||
            std::ranges::find(names, text) != names.end()) {
            continue;
        }
        if (entry.is_directory() && leads_to_one(names, text)) {
            if (stdfs::is_symlink(view / name)) {
                stdfs::remove(view / name);
            }
            mirror(install, view, name, names);
            continue;
        }
        const stdfs::file_status present = stdfs::symlink_status(view / name);
        if (stdfs::is_symlink(present)) {
            if (stdfs::read_symlink(view / name) == entry.path()) {
                continue;
            }
            stdfs::remove(view / name);
        } else if (stdfs::exists(present)) {
            continue;
        }
        stdfs::create_symlink(entry.path(), view / name);
    }
}

} // namespace

bool is_steam_made(const std::filesystem::path& path) {
    const std::optional<std::string> owner = data_resource(path, kMadeResource);
    return owner && std::ranges::any_of(*owner, [](char byte) {
               return byte != '\0';
           });
}

MadePrograms::MadePrograms(const std::filesystem::path& data_dir,
                           const content::InstallRecord& record, std::vector<std::string> names)
    : dir_(app_folder(data_dir, record.app_id)), install_(std::filesystem::absolute(record.path)),
      depots_(record.depots), names_(std::move(names)) {
    load();
}

std::filesystem::path MadePrograms::folder() const {
    return dir_ / "game" / install_.filename();
}

const MadePrograms::Program* MadePrograms::program(const std::string& name) const {
    const auto found = std::ranges::find_if(programs_, [&name](const Program& known) {
        return known.source.name == name;
    });
    return found == programs_.end() ? nullptr : &*found;
}

bool MadePrograms::same_build(const Program& program) const {
    return std::ranges::any_of(depots_, [&program](const content::InstalledDepot& depot) {
        return depot.depot_id == program.source.depot_id &&
               depot.manifest_id == program.source.manifest_id;
    });
}

bool MadePrograms::has_sources() const {
    return std::ranges::all_of(names_, [this](const std::string& name) {
        const Program* known = program(name);
        return known != nullptr && same_build(*known) &&
               file_sha1(depot_dir() / name) == known->source_sha1;
    });
}

void MadePrograms::took_sources(std::vector<content::DepotFile> files) {
    programs_.clear();
    for (content::DepotFile& file : files) {
        std::string digest = file_sha1(depot_dir() / file.name);
        programs_.push_back({std::move(file), std::move(digest), {}, {}});
    }
    save();
}

bool MadePrograms::fit(const std::filesystem::path& prefix) const {
    const std::map<std::string, std::uint64_t> folders = checked_folders(prefix);
    return std::ranges::all_of(names_, [&](const std::string& name) {
        const Program* known = program(name);
        return known != nullptr && same_build(*known) && !known->folders.empty() &&
               std::ranges::includes(folders, known->folders) && !known->made_sha1.empty() &&
               file_sha1(folder() / name) == known->made_sha1;
    });
}

void MadePrograms::accept(const std::filesystem::path& folder,
                          const std::filesystem::path& prefix) {
    for (Program& known : programs_) {
        const std::filesystem::path made = folder / known.source.name;
        if (!is_steam_made(made)) {
            throw ProgramNotMade("Steam left " + known.source.name + " unmade");
        }
        const std::string bytes = fs::read_file(made);
        const std::filesystem::path place = this->folder() / known.source.name;
        std::filesystem::create_directories(place.parent_path());
        fs::write_file_atomically(place, bytes, fs::kSharedFile);
        known.made_sha1 = crypto::to_hex(crypto::sha1(bytes));
        known.folders = checked_folders(prefix);
    }
    save();
}

void MadePrograms::forget(const std::filesystem::path& data_dir, std::uint32_t app_id) {
    std::filesystem::remove_all(app_folder(data_dir, app_id));
}

std::filesystem::path MadePrograms::game_folder() const {
    mirror(install_, folder(), {}, names_);
    return folder();
}

void MadePrograms::load() {
    const std::filesystem::path file = dir_ / kStoreFile;
    if (!std::filesystem::is_regular_file(file)) {
        return;
    }
    const kv::Node root = kv::parse_text(fs::read_file(file));
    for (const kv::Node& node : root.children) {
        std::map<std::string, std::uint64_t> folders;
        if (const kv::Node* kept = node.find(kFolders)) {
            for (const kv::Node& folder : kept->children) {
                folders.emplace(folder.key, kv::number_of<std::uint64_t>(folder.value));
            }
        }
        programs_.push_back(
            {{std::string(node.text("name")), kv::number_of<std::uint32_t>(node.text("depot")),
              kv::number_of<std::uint64_t>(node.text("manifest"))},
             std::string(node.text("depot_sha1")),
             std::string(node.text("made_sha1")),
             std::move(folders)});
    }
}

void MadePrograms::save() const {
    kv::Node root;
    for (const Program& known : programs_) {
        kv::Node node;
        node.key = "program";
        node.add("name", known.source.name);
        node.add("depot", std::to_string(known.source.depot_id));
        node.add("manifest", std::to_string(known.source.manifest_id));
        node.add("depot_sha1", known.source_sha1);
        node.add("made_sha1", known.made_sha1);
        kv::Node folders;
        folders.key = kFolders;
        for (const auto& [path, index] : known.folders) {
            folders.add(path, std::to_string(index));
        }
        node.children.push_back(std::move(folders));
        root.children.push_back(std::move(node));
    }
    std::filesystem::create_directories(dir_);
    fs::write_file_atomically(dir_ / kStoreFile, kv::write_text(root), fs::kSharedFile);
}

} // namespace fumarole::launch
