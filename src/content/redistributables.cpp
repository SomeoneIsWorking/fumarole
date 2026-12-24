#include "content/redistributables.h"

#include "content/depots.h"
#include "fs/relative_path.h"

#include <lucent/text.h>

#include <algorithm>
#include <optional>
#include <string>

namespace fumarole::content {

namespace {

constexpr std::string_view kInstallScript = "installscript.vdf";

bool is_install_script(const std::filesystem::path& relative) {
    return lucent::text::ascii_iequals(relative.filename().string(), kInstallScript);
}

// The manifest of `depot_id` as `source` installed it, if it did.
std::optional<Manifest> installed_manifest(const InstallRecord& source, std::uint32_t depot_id,
                                           const InstallStore& store) {
    if (!source.complete) {
        return std::nullopt;
    }
    auto installed = std::ranges::find(source.depots, depot_id, &InstalledDepot::depot_id);
    if (installed == source.depots.end()) {
        return std::nullopt;
    }
    return store.load_manifest(installed->depot_id, installed->manifest_id);
}

} // namespace

Redistributables redistributables_of(const kv::Node& app_info, const InstallRecord& game,
                                     const Installs& installs) {
    const InstallStore& store = installs.store();
    Redistributables out;
    for (const auto& [depot, script] : installs.install_scripts(game)) {
        out.own.push_back({game.path / fs::relative_path(script), game.path});
    }
    for (const SharedDepot& shared : shared_depots(app_info, game.platform)) {
        const std::optional<InstallRecord> source = store.load(shared.app_id, game.platform.os);
        const std::optional<Manifest> manifest =
            source ? installed_manifest(*source, shared.depot_id, store) : std::nullopt;
        if (!source || !manifest) {
            out.missing.push_back(shared.depot_id);
            continue;
        }
        for (const FileMapping& file : manifest->files()) {
            std::filesystem::path relative = fs::relative_path(file.filename());
            if ((file.flags() & kFileFlagDirectory) == 0 && is_install_script(relative)) {
                out.scripts.push_back({source->path / relative, source->path});
            }
        }
    }
    return out;
}

} // namespace fumarole::content
