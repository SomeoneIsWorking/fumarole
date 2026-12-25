#include "cli/steam_made_game.h"

#include "fs/atomic_file.h"
#include "fs/file_lock.h"
#include "launch/program_maker.h"
#include "launch/program_not_made.h"
#include "launch/wine_prefix.h"

#include <lucent/log.h>
#include <lucent/text.h>

#include <chrono>
#include <cstdio>
#include <exception>
#include <format>
#include <fstream>
#include <utility>

namespace fumarole::cli {

namespace {

constexpr const char* kStepProgram = "game-program";
constexpr const char* kStepClientFiles = "client-files";
constexpr const char* kStepMade = "made";

} // namespace

SteamMadeGame::SteamMadeGame(const Config& config, const content::InstallRecord& record,
                             std::vector<std::string> names, bool progress)
    : record_(record), programs_(config.data_dir(), record, std::move(names)),
      client_(std::filesystem::absolute(config.data_dir()) / "steam-client"),
      data_dir_(std::filesystem::absolute(config.data_dir())),
      prefix_(launch::WinePrefix::shared(config.data_dir(), config.user_name()).root()),
      steps_(config.launch_steps()), progress_(progress) {
}

bool SteamMadeGame::made() const {
    return programs_.fit(prefix_);
}

std::filesystem::path SteamMadeGame::agreement() const {
    return data_dir_ / "made-programs" / "agreed";
}

bool SteamMadeGame::agreed(bool now) const {
    if (now && !std::filesystem::exists(agreement())) {
        std::filesystem::create_directories(agreement().parent_path());
        fs::write_file_atomically(agreement(), "", fs::kSharedFile);
    }
    return now || std::filesystem::exists(agreement());
}

std::string SteamMadeGame::consent_json() const {
    return "{\"event\":\"needs-consent\",\"app_id\":" + std::to_string(record_.app_id) +
           ",\"download_bytes\":" + std::to_string(client_.missing_bytes()) + "}";
}

void SteamMadeGame::report(const std::string& step, std::uint64_t done, std::uint64_t total) const {
    lucent::info("launch", "app {}: making the game's program: {}", record_.app_id, step);
    say(std::format("{{\"event\":\"making-program\",\"app_id\":{},\"step\":{},"
                    "\"bytes_done\":{},\"bytes_total\":{}}}",
                    record_.app_id, lucent::text::json_quote(step), done, total));
}

void SteamMadeGame::report_failure(const std::string& reason) const {
    say(std::format("{{\"event\":\"program-not-made\",\"app_id\":{},\"reason\":{}}}",
                    record_.app_id, lucent::text::json_quote(reason)));
}

void SteamMadeGame::say(const std::string& line) const {
    if (progress_) {
        std::printf("%s\n", line.c_str());
        std::fflush(stdout);
    }
    if (!steps_.empty()) {
        std::ofstream(steps_, std::ios::app) << line << '\n';
    }
}

void SteamMadeGame::fetch(const content::Installer& installer, const kv::Node& app_info) {
    try {
        if (!programs_.has_sources()) {
            report(kStepProgram);
            programs_.took_sources(
                installer.fetch_files(record_, app_info, programs_.names(), programs_.depot_dir()));
        }
        if (const std::uint64_t bytes = client_.missing_bytes(); bytes != 0) {
            report(kStepClientFiles, 0, bytes);
            client_.fetch([this](std::uint64_t done, std::uint64_t total) {
                report(kStepClientFiles, done, total);
            });
        }
    } catch (const std::exception& failure) {
        throw launch::ProgramNotMade(failure.what());
    }
}

content::InstallRecord SteamMadeGame::ready(const launch::WineLauncher& launcher,
                                            const launch::WineLaunchRequest& request,
                                            const account::StoredAccount& account) {
    const launch::WineCommand command = launcher.ready(request);
    std::filesystem::create_directories(data_dir_ / "made-programs");
    // One making at a time: Valve's library has one folder.
    const fs::FileLock lock(data_dir_ / "made-programs" / "lock");
    launch::ProgramMaker::clear(command.prefix);
    if (!programs_.fit(command.prefix)) {
        const auto start = std::chrono::steady_clock::now();
        const launch::ProgramMaker maker(
            client_, data_dir_ / "logs" / (std::to_string(record_.app_id) + "-program.log"));
        maker.make(programs_, record_, command, account, [this](const std::string& step) {
            report(step);
        });
        report(kStepMade);
        lucent::info(
            "launch", "app {}: Steam made the program in {:.0f} s", record_.app_id,
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    }
    content::InstallRecord started = record_;
    started.path = programs_.game_folder();
    return started;
}

} // namespace fumarole::cli
