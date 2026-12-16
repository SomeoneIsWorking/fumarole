#include "cli/arguments.h"

#include <charconv>

namespace fumarole::cli {

std::optional<std::uint32_t> parse_app_id(std::string_view text) {
    std::uint32_t app_id = 0;
    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), app_id);
    if (ec != std::errc() || ptr != text.data() + text.size() || app_id == 0) {
        return std::nullopt;
    }
    return app_id;
}

bool is_os(std::string_view os) {
    return os == "windows" || os == "macos" || os == "linux";
}

} // namespace fumarole::cli
