#include "launch/popcap_wrapper.h"

#include "fs/read_file.h"

#include <algorithm>
#include <cctype>

namespace fumarole::launch {

namespace {

constexpr std::string_view kVistaCompliant = R"(<Boolean id="VistaCompliant">true</Boolean>)";
constexpr std::string_view kRegistryKey = R"(<String id="RegistryKey">)";
constexpr std::string_view kProcessPrefix = "popcapgame";
constexpr std::string_view kProcessSuffix = ".exe";
constexpr std::string_view kDefaultResolution = "GetAppDefaultRes";
constexpr std::string_view kSoftware = "Software\\";
constexpr std::string_view kPopcap = "PopCap\\";

std::filesystem::path partner_file(const std::filesystem::path& install_dir) {
    return install_dir / "properties" / "partner.xml";
}

// The file's bytes; empty when there is none.
std::string text_of(const std::filesystem::path& file) {
    return std::filesystem::is_regular_file(file) ? fs::read_file(file) : std::string();
}

std::string registry_key(std::string_view partner) {
    const std::size_t begin = partner.find(kRegistryKey);
    if (begin == std::string_view::npos) {
        return {};
    }
    partner.remove_prefix(begin + kRegistryKey.size());
    return std::string(partner.substr(0, partner.find('<')));
}

// `popcapgame<digit>.exe` wherever the wrapper holds it.
std::vector<std::string> process_names(std::string_view program) {
    std::vector<std::string> names;
    for (std::size_t at = program.find(kProcessPrefix); at != std::string_view::npos;
         at = program.find(kProcessPrefix, at + 1)) {
        const std::string_view name =
            program.substr(at, kProcessPrefix.size() + 1 + kProcessSuffix.size());
        if (name.ends_with(kProcessSuffix) &&
            std::isdigit(static_cast<unsigned char>(name[kProcessPrefix.size()])) != 0 &&
            std::ranges::find(names, name) == names.end()) {
            names.emplace_back(name);
        }
    }
    return names;
}

} // namespace

bool popcap_wrapper_needs_changedir(const std::filesystem::path& install_dir) {
    return text_of(partner_file(install_dir)).find(kVistaCompliant) != std::string::npos;
}

PopcapSettings popcap_settings(const std::filesystem::path& executable) {
    const std::filesystem::path install_dir = executable.parent_path();
    const std::string partner = text_of(partner_file(install_dir));
    if (partner.empty()) {
        return {};
    }
    PopcapSettings settings;
    settings.processes = process_names(text_of(executable));
    settings.picks_resolution =
        text_of(install_dir / "compat.cfg").find(kDefaultResolution) != std::string::npos;
    const std::string key = registry_key(partner);
    const std::size_t slash = key.find_last_of('\\');
    if (slash != std::string::npos && slash + 1 < key.size()) {
        const std::string start = std::string(kPopcap) + key.substr(slash + 1);
        if (start != key) {
            settings.start_key = std::string(kSoftware) + start;
            settings.kept_key = std::string(kSoftware) + key;
        }
    }
    return settings;
}

} // namespace fumarole::launch
