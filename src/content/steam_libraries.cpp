#include "content/steam_libraries.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "fs/relative_path.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

namespace fumarole::content {

namespace {

// Each root's libraries, the root itself first; a library two roots list is kept once.
std::vector<std::filesystem::path>
libraries_of(const std::vector<std::filesystem::path>& steam_roots) {
    std::vector<std::filesystem::path> found;
    const auto add = [&found](const std::filesystem::path& library) {
        std::error_code error;
        std::filesystem::path canonical = std::filesystem::canonical(library, error);
        if (!error && std::filesystem::is_directory(canonical / "steamapps", error) &&
            std::ranges::find(found, canonical) == found.end()) {
            found.push_back(std::move(canonical));
        }
    };
    for (const std::filesystem::path& root : steam_roots) {
        add(root);
        const std::filesystem::path folders = root / "steamapps" / "libraryfolders.vdf";
        if (!std::filesystem::is_regular_file(folders)) {
            continue;
        }
        const kv::Node listed = kv::parse_text(fs::read_file(folders));
        if (const kv::Node* entries = listed.find("libraryfolders")) {
            for (const kv::Node& entry : entries->children) {
                if (std::string_view path = entry.text("path"); !path.empty()) {
                    add(std::filesystem::path(std::string(path)));
                }
            }
        }
    }
    return found;
}

// Every tool Valve or a player adds that runs Windows builds is a Proton by name; the others are
// runtimes for Linux builds.
bool runs_windows_builds(std::string_view tool) {
    return lucent::text::ascii_lower(tool).find("proton") != std::string::npos;
}

std::string app_text(std::uint32_t app_id) {
    return "app " + std::to_string(app_id);
}

} // namespace

bool same_folder(const std::filesystem::path& a, const std::filesystem::path& b) {
    std::error_code error;
    return std::filesystem::weakly_canonical(a, error) ==
           std::filesystem::weakly_canonical(b, error);
}

SteamLibraries::SteamLibraries(const std::vector<std::filesystem::path>& steam_roots,
                               std::filesystem::path choice, std::function<bool()> running,
                               std::string system)
    : roots_(steam_roots), libraries_(libraries_of(steam_roots)), choice_(std::move(choice)),
      running_(std::move(running)), system_(std::move(system)) {
}

std::optional<std::filesystem::path> SteamLibraries::known(const std::filesystem::path& dir) const {
    std::error_code error;
    std::filesystem::path library = std::filesystem::canonical(dir, error);
    if (error || std::ranges::find(libraries_, library) == libraries_.end()) {
        return std::nullopt;
    }
    return library;
}

std::filesystem::path SteamLibraries::resolve(const std::filesystem::path& dir) const {
    if (std::optional<std::filesystem::path> library = known(dir)) {
        return *library;
    }
    std::string listed;
    for (const std::filesystem::path& each : libraries_) {
        listed += (listed.empty() ? "" : ", ") + each.string();
    }
    throw std::runtime_error(dir.string() + " is not a Steam library here" +
                             (listed.empty() ? "; there is none" : "; there are " + listed));
}

std::optional<std::filesystem::path> SteamLibraries::default_library() const {
    if (std::filesystem::is_regular_file(choice_)) {
        return std::filesystem::path(lucent::text::trim(fs::read_file(choice_)));
    }
    if (libraries_.empty()) {
        return std::nullopt;
    }
    return libraries_.front();
}

void SteamLibraries::choose_default(const std::filesystem::path& dir) const {
    const std::filesystem::path library = resolve(dir);
    std::filesystem::create_directories(choice_.parent_path());
    fs::write_file_atomically(choice_, library.string() + "\n", fs::kSharedFile);
}

std::optional<std::filesystem::path>
SteamLibraries::holding(const std::filesystem::path& folder) const {
    std::error_code error;
    const std::filesystem::path parent =
        std::filesystem::weakly_canonical(folder, error).parent_path();
    const auto found = std::ranges::find_if(libraries_, [&](const std::filesystem::path& library) {
        return same_folder(common_folder(library), parent);
    });
    return found == libraries_.end() ? std::nullopt : std::optional(*found);
}

std::optional<SteamInstall> SteamLibraries::find(std::uint32_t app_id) const {
    std::optional<SteamInstall> under_way;
    for (const std::filesystem::path& library : libraries_) {
        std::optional<SteamInstall> install = read_steam_install(library, app_id);
        if (install && install->fully_installed()) {
            return install;
        }
        if (install && !under_way) {
            under_way = std::move(install);
        }
    }
    return under_way;
}

std::vector<SteamInstall> SteamLibraries::installed() const {
    std::vector<SteamInstall> found;
    for (const std::filesystem::path& library : libraries_) {
        for (SteamInstall& install : steam_installs_in(library)) {
            if (install.fully_installed() &&
                std::ranges::find(found, install.app_id, &SteamInstall::app_id) == found.end()) {
                found.push_back(std::move(install));
            }
        }
    }
    return found;
}

std::string SteamLibraries::chosen_tool(std::uint32_t app_id) const {
    for (const std::filesystem::path& root : roots_) {
        const std::filesystem::path config = root / "config" / "config.vdf";
        if (!std::filesystem::is_regular_file(config)) {
            continue;
        }
        const kv::Node settings = kv::parse_text(fs::read_file(config));
        const std::string_view tool =
            settings.text("InstallConfigStore/Software/Valve/Steam/CompatToolMapping/" +
                          std::to_string(app_id) + "/name");
        if (!tool.empty()) {
            return std::string(tool);
        }
    }
    return {};
}

bool SteamLibraries::keeps(const InstallRecord& record) const {
    if (const std::optional<SteamInstall> install = find(record.app_id);
        install && install->fully_installed()) {
        return same_build(record, *install);
    }
    // Steam had this very build until fumarole took its manifest away.
    if (record.in_steam()) {
        return true;
    }
    const std::string& systems = record.facts.oslist;
    const std::string& native = system_;
    if (native != "linux") {
        return record.platform.os == native && names_os(systems, native);
    }
    std::string tool = chosen_tool(record.app_id);
    if (tool.empty()) {
        tool = record.facts.valve_tool;
    }
    if (names_os(systems, native) && !(names_os(systems, "windows") && runs_windows_builds(tool))) {
        return record.platform.os == native;
    }
    return record.platform.os == "windows" && names_os(systems, "windows");
}

std::filesystem::path SteamLibraries::folder_in(const std::filesystem::path& library,
                                                const InstallRecord& record) const {
    const std::string folder = fs::relative_path(record.facts.install_dir).string();
    return common_folder(library) /
           (keeps(record) ? folder : folder + " (" + record.platform.os + ")");
}

std::optional<std::filesystem::path>
SteamLibraries::place(const InstallRecord& record,
                      const std::optional<std::filesystem::path>& library) const {
    if (const std::optional<SteamInstall> install = find(record.app_id);
        install && install->fully_installed() && same_build(record, *install)) {
        return install->path;
    }
    const std::optional<std::filesystem::path> chosen = library ? library : default_library();
    return chosen ? std::optional(folder_in(resolve(*chosen), record)) : std::nullopt;
}

bool SteamLibraries::holds_other_build(const InstallRecord& record) const {
    const std::optional<SteamInstall> install = install_at(record.app_id, record.path);
    return install && install->fully_installed() && !same_build(record, *install);
}

void SteamLibraries::check_folder(const InstallRecord& record,
                                  const std::filesystem::path& leaving) const {
    if (holds_other_build(record)) {
        throw std::runtime_error(record.path.string() + " holds Steam's own build of " +
                                 app_text(record.app_id) + ", not the " + record.platform.os +
                                 " one");
    }
    if (!holding(record.path)) {
        return;
    }
    for (const std::filesystem::path& library : libraries_) {
        const std::optional<SteamInstall> install = read_steam_install(library, record.app_id);
        if (!install || !install->fully_installed() || same_folder(install->path, record.path) ||
            (!leaving.empty() && same_folder(install->path, leaving))) {
            continue;
        }
        if (same_build(record, *install)) {
            throw std::runtime_error("Steam already has this build of " + app_text(record.app_id) +
                                     " at " + install->path.string());
        }
    }
}

std::optional<SteamInstall> SteamLibraries::install_at(std::uint32_t app_id,
                                                       const std::filesystem::path& folder) const {
    const std::optional<std::filesystem::path> library = holding(folder);
    std::optional<SteamInstall> install =
        library ? read_steam_install(*library, app_id) : std::nullopt;
    if (install && !same_folder(install->path, folder)) {
        return std::nullopt;
    }
    return install;
}

void SteamLibraries::check_idle(std::uint32_t app_id, const std::filesystem::path& folder) const {
    const std::optional<SteamInstall> install = install_at(app_id, folder);
    if (!install) {
        return;
    }
    if (running_()) {
        throw SteamRunning("Steam is running and has " + install->name + " (" + app_text(app_id) +
                           ") installed; close Steam and try again");
    }
    if (!install->fully_installed() || install->update_started()) {
        throw std::runtime_error("Steam has not finished downloading " + install->name + " (" +
                                 app_text(app_id) + "); let it finish in Steam first");
    }
}

kv::Node SteamLibraries::state_at(std::uint32_t app_id, const std::filesystem::path& folder) const {
    std::optional<SteamInstall> install = install_at(app_id, folder);
    return install ? std::move(install->state) : kv::Node{};
}

void SteamLibraries::withdraw(std::uint32_t app_id, const std::filesystem::path& folder) const {
    if (const std::optional<SteamInstall> install = install_at(app_id, folder)) {
        std::filesystem::remove(steam_manifest_path(install->library, app_id));
    }
}

SteamView SteamLibraries::publish(InstallRecord& record,
                                  const std::map<std::uint32_t, std::string>& scripts) const {
    const std::optional<std::filesystem::path> library = holding(record.path);
    if (!library || record.path.filename() != record.facts.install_dir || !keeps(record)) {
        record.steam_state = {};
        return SteamView::None;
    }
    const std::filesystem::path manifest = steam_manifest_path(*library, record.app_id);
    const bool running = running_();
    if (running && std::filesystem::exists(manifest)) {
        lucent::warn("steam",
                     "app {}: Steam is running and has a manifest of its own; close Steam and run "
                     "`fumarole update {}` to let it know this build",
                     record.app_id, record.app_id);
        record.steam_state = {};
        return SteamView::Held;
    }
    kv::Node root;
    root.children.push_back(
        app_state(record, scripts,
                  std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())));
    fs::write_file_atomically(manifest, kv::write_text(root), fs::kSharedFile);
    record.steam_state = std::move(root.children.front());
    if (running) {
        lucent::info("steam", "app {}: Steam shows it at its next start", record.app_id);
        return SteamView::SharedAtNextStart;
    }
    lucent::info("steam", "app {}: Steam has it as installed in {}", record.app_id,
                 library->string());
    return SteamView::Shared;
}

} // namespace fumarole::content
