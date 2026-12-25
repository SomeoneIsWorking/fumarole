#include "launch/prefix_update.h"

#include "fs/atomic_file.h"
#include "fs/read_file.h"
#include "launch/child_process.h"
#include "launch/dll_overrides.h"
#include "launch/wine_build.h"

#include <lucent/log.h>
#include <lucent/wine_prefix.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace fumarole::launch {

namespace stdfs = std::filesystem;

namespace {

constexpr const char* kSystemFile = "kernel32.dll";
// Here while the prefix is set up, saying whether another Wine session ran in it at the start.
constexpr const char* kMakingFile = ".fumarole-making";
constexpr const char* kAlone = "alone";
constexpr const char* kBesideOthers = "beside others";
// Wine's note of the build that last updated the prefix.
constexpr const char* kUpdateStamp = ".update-timestamp";
constexpr const char* kUpdatesOff = "disable";
// Proton's script writes it once its copy into a new prefix is done, and copies again without it.
constexpr const char* kProtonCopied = "creation_sync_guard";

using Environment = std::vector<std::pair<std::string, std::string>>;

bool is_there(const stdfs::path& path) {
    std::error_code error;
    return stdfs::exists(path, error);
}

// Why the prefix cannot run games as it is; empty when it can.
std::string missing_part(const stdfs::path& prefix, const stdfs::path& wine) {
    for (const char* registry : {"system.reg", "user.reg"}) {
        if (!is_there(prefix / registry)) {
            return registry;
        }
    }
    const stdfs::path windows = prefix / "drive_c" / "windows";
    if (!is_there(windows / "system32" / kSystemFile)) {
        return std::string("system32/") + kSystemFile;
    }
    const bool runs_32_bit =
        fs::read_file(prefix / "system.reg").find("\n#arch=win32") == std::string::npos &&
        !lucent::wine_prefix::builtin_file(wine, "i386", kSystemFile).empty();
    if (runs_32_bit && !is_there(windows / "syswow64" / kSystemFile)) {
        return std::string("syswow64/") + kSystemFile;
    }
    return {};
}

void add_overrides(Environment& environment, const char* added) {
    const auto overrides = std::ranges::find(environment, kDllOverridesVariable,
                                             &std::pair<std::string, std::string>::first);
    overrides->second = with_dll_overrides(overrides->second, added);
}

// Ends what a stopped making left running, which can wait for an answer for ever. A session that
// was there before the making may hold a game and stays.
void end_left_session(const WineCommand& command, const stdfs::path& wineserver) {
    const stdfs::path making = command.prefix / kMakingFile;
    if (is_there(making) && fs::read_file(making) == kAlone &&
        lucent::wine_prefix::is_in_use(command.prefix)) {
        lucent::info("launch", "prefix {}: ending the session a stopped start left",
                     command.prefix.string());
        run_and_wait(wineserver, {"-k"}, command.environment);
        run_and_wait(wineserver, {"-w"}, command.environment);
    }
}

} // namespace

bool is_half_made(const WineCommand& command) {
    if (is_there(command.prefix / kMakingFile)) {
        return true;
    }
    if (!is_there(command.prefix / "drive_c" / "windows") ||
        (command.wrapper && !is_there(command.prefix / kProtonCopied))) {
        return false;
    }
    const std::string missing = missing_part(command.prefix, command.wine);
    if (!missing.empty()) {
        lucent::warn("launch", "prefix {}: half made, without {}", command.prefix.string(),
                     missing);
    }
    return !missing.empty();
}

void update_prefix(const WineCommand& command, bool microsoft_mscoree, const stdfs::path& cache) {
    const bool half_made = is_half_made(command);
    const bool no_mono = !microsoft_mscoree && !finds_mono(command.wine, cache);
    lucent::info("launch", "prefix {}: {} {}{}", command.prefix.string(),
                 half_made ? "completing for" : "updating for", command.wine.string(),
                 microsoft_mscoree ? " with mscoree off"
                 : no_mono         ? " without Mono, which this Wine does not have"
                                   : "");
    Environment environment = command.environment;
    if (microsoft_mscoree) {
        // .NET's native image services start with the update's session and need mscoree.
        add_overrides(environment, "mscoree=;mscorsvw.exe=d");
    } else if (no_mono) {
        add_overrides(environment, "mscoree=");
    }
    const stdfs::path wineserver = command.wine.parent_path() / "wineserver";
    end_left_session(command, wineserver);

    const stdfs::path making = command.prefix / kMakingFile;
    const stdfs::path stamp = command.prefix / kUpdateStamp;
    fs::write_file_atomically(
        making, lucent::wine_prefix::is_in_use(command.prefix) ? kBesideOthers : kAlone,
        fs::kSharedFile);
    const std::string stamped = is_there(stamp) ? fs::read_file(stamp) : std::string();
    if (half_made) {
        stdfs::remove(stamp);
    }
    // Wine's start updates a prefix that needs it; `-u` would do it a second time.
    const int updated = run_and_wait(command.wine, {"wineboot"}, environment);
    const int ended = run_and_wait(wineserver, {"-w"}, environment);
    const std::string missing = missing_part(command.prefix, command.wine);
    if (updated != 0 || ended != 0 || !missing.empty()) {
        throw std::runtime_error("updating prefix " + command.prefix.string() +
                                 " failed: wineboot exited " + std::to_string(updated) +
                                 ", wineserver -w " + std::to_string(ended) +
                                 (missing.empty() ? "" : "; it has no " + missing));
    }
    if (stamped.starts_with(kUpdatesOff)) {
        fs::write_file_atomically(stamp, stamped, fs::kSharedFile);
    }
    stdfs::remove(making);
}

} // namespace fumarole::launch
