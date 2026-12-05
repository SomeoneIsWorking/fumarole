#include "launch/wine_file_marker.h"

#include <array>
#include <fstream>
#include <string_view>

namespace fumarole::launch {

namespace {

// Wine marks its builtin and placeholder PE files with this text at offset 0x40.
constexpr std::streamoff kWineMarkerOffset = 0x40;
constexpr std::string_view kWineMarker = "Wine ";

} // namespace

bool is_wine_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::array<char, kWineMarker.size()> marker{};
    file.seekg(kWineMarkerOffset);
    file.read(marker.data(), static_cast<std::streamsize>(marker.size()));
    return file && std::string_view(marker.data(), marker.size()) == kWineMarker;
}

} // namespace fumarole::launch
