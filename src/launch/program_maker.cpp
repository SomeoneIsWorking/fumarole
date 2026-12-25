#include "launch/program_maker.h"

#include "content/steam_installs.h"
#include "fs/atomic_file.h"
#include "launch/piped_child.h"
#include "launch/program_maker_contract.h"
#include "launch/program_not_made.h"

#include <lucent/log.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace fumarole::launch {

namespace {

constexpr const char* kMarkedFiles = "checkguid";
// Steam's folder while a program is made. It is on C: because Steam's module opens it by its file
// index, for which Wine searches everything on the drive the folder is on: on Z: that is the
// player's files, for minutes.
constexpr const char* kSteamFolder = "steam";
constexpr std::chrono::seconds kGrace{20};

std::string with_backslashes(std::string name) {
    std::ranges::replace(name, '/', '\\');
    return name;
}

kv::Node block(std::string key, std::vector<kv::Node> children) {
    kv::Node node;
    node.key = std::move(key);
    node.children = std::move(children);
    return node;
}

// The account's settings in the library's folder with Steam Cloud off: this program only asks for
// the game's program.
std::string settings_without_cloud() {
    kv::Node off;
    off.key = "CloudEnabled";
    off.value = "0";
    return kv::write_text(
        block("", {block("UserLocalConfigStore",
                         {block("Software", {block("Valve", {block("Steam", {off})})})})}));
}

std::filesystem::path steam_folder(const std::filesystem::path& prefix) {
    return staged_folder(prefix) / kSteamFolder;
}

// Steam's folder for one making, gone with the object however the making ends.
class SteamFolder {
  public:
    explicit SteamFolder(const std::filesystem::path& prefix) : path_(steam_folder(prefix)) {
        std::filesystem::remove_all(path_);
    }
    ~SteamFolder() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
        if (error) {
            lucent::warn("launch", "{} is not removed: {}", path_.string(), error.message());
        }
    }
    SteamFolder(const SteamFolder&) = delete;
    SteamFolder& operator=(const SteamFolder&) = delete;

    const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

// Ends the Wine session the program started, so the game's own starts on the game's display.
void end_session(const WineCommand& ready, const std::filesystem::path& log) {
    PipedChild server({(ready.wine.parent_path() / "wineserver").string(), "-w"}, ready.environment,
                      {}, log);
    if (server.wait(std::chrono::steady_clock::now() + kGrace) != 0) {
        lucent::warn("launch", "the prefix's Wine session has not ended");
    }
}

} // namespace

std::filesystem::path ProgramMaker::lay_out(const std::filesystem::path& steam,
                                            const MadePrograms& programs,
                                            const content::InstallRecord& record,
                                            const account::StoredAccount& account) const {
    client_.copy_to(steam);
    const std::string folder = record.path.filename().string();
    content::InstallRecord installed = record;
    installed.facts.install_dir = folder;
    installed.facts.owner = account.steam_id;
    kv::Node state = content::app_state(
        installed, {}, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    kv::Node marked;
    marked.key = kMarkedFiles;
    for (const std::string& name : programs.names()) {
        marked.add(std::to_string(marked.children.size()), with_backslashes(name));
    }
    std::erase_if(state.children, [](const kv::Node& node) {
        return node.key == kMarkedFiles;
    });
    state.children.push_back(std::move(marked));

    const std::filesystem::path manifest = content::steam_manifest_path(steam, record.app_id);
    const std::filesystem::path game = content::common_folder(steam) / folder;
    for (const std::string& name : programs.names()) {
        std::filesystem::create_directories((game / name).parent_path());
        std::filesystem::copy_file(programs.depot_dir() / name, game / name);
        std::filesystem::permissions(game / name, std::filesystem::perms::owner_write,
                                     std::filesystem::perm_options::add);
    }
    fs::write_file_atomically(manifest, kv::write_text(block("", {std::move(state)})),
                              fs::kSharedFile);

    // Steam's folder of an account is named after the low half of its id.
    const std::filesystem::path settings = steam / "userdata" /
                                           std::to_string(account.steam_id & 0xffffffffU) /
                                           "config" / "localconfig.vdf";
    std::filesystem::create_directories(settings.parent_path());
    fs::write_file_atomically(settings, settings_without_cloud(), fs::kSharedFile);
    return game;
}

void ProgramMaker::run(const content::InstallRecord& record, const WineCommand& ready,
                       const account::StoredAccount& account, const OnStep& on_step) const {
    std::vector<std::string> words{ready.wrapper.value_or(ready.wine).string(),
                                   staged_path(kProgramMakerName), staged_path(kSteamFolder),
                                   std::to_string(record.app_id)};
    std::vector<std::pair<std::string, std::string>> environment = ready.environment;
    // It shows nothing, and must not tie the prefix's session to the caller's display.
    environment.insert(environment.end(), {{"DISPLAY", ""}, {"WAYLAND_DISPLAY", ""}});

    std::filesystem::create_directories(log_.parent_path());
    std::ofstream(log_, std::ios::trunc).close();
    std::ofstream said(log_, std::ios::binary | std::ios::app);
    PipedChild child(words, environment, account::account_json(account) + "\n", log_);
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(kProgramMakerSeconds) + kGrace;
    std::string reason;
    bool shared = false;
    std::string line;
    PipedChild::Read read = PipedChild::Read::Line;
    while ((read = child.line(line, deadline)) == PipedChild::Read::Line) {
        if (!line.starts_with(kReportPrefix)) {
            said << line << '\n';
            continue;
        }
        const std::string step = line.substr(std::string_view(kReportPrefix).size());
        lucent::info("launch", "app {}: Steam's program maker: {}", record.app_id, step);
        if (step.starts_with(kStepFailed)) {
            reason = step.substr(std::string_view(kStepFailed).size());
        } else if (step == kStepSessionShared) {
            shared = true;
        } else {
            on_step(step);
        }
    }
    // A closed stdin tells it to put the prefix back as it was and end.
    child.close_input();
    const std::optional<int> status = child.wait(std::chrono::steady_clock::now() + kGrace);
    if (!shared && status) {
        end_session(ready, log_);
    }
    if (status != 0) {
        if (reason.empty()) {
            reason = read == PipedChild::Read::Late || !status
                         ? "Steam's client did not finish in time"
                         : "Steam's client ended with " + std::to_string(*status);
        }
        throw ProgramNotMade(reason);
    }
}

void ProgramMaker::make(MadePrograms& programs, const content::InstallRecord& record,
                        const WineCommand& ready, const account::StoredAccount& account,
                        const OnStep& on_step) const {
    const SteamFolder steam(ready.prefix);
    const std::filesystem::path game = lay_out(steam.path(), programs, record, account);
    // Its own log of the making, which it writes once the file is there.
    const std::filesystem::path making = steam.path() / "logs" / "custom_log.txt";
    std::filesystem::create_directories(making.parent_path());
    std::ofstream(making).close();
    try {
        run(record, ready, account, on_step);
        programs.accept(game, ready.prefix);
    } catch (const ProgramNotMade&) {
        std::ofstream(log_, std::ios::binary | std::ios::app)
            << std::ifstream(making, std::ios::binary).rdbuf();
        throw;
    }
}

void ProgramMaker::clear(const std::filesystem::path& prefix) {
    std::filesystem::remove_all(steam_folder(prefix));
}

} // namespace fumarole::launch
