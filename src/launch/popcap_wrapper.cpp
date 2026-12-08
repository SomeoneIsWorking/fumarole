#include "launch/popcap_wrapper.h"

#include "fs/read_file.h"

#include <string>
#include <string_view>

namespace fumarole::launch {

namespace {

constexpr std::string_view kVistaCompliant = R"(<Boolean id="VistaCompliant">true</Boolean>)";

} // namespace

bool popcap_wrapper_needs_changedir(const std::filesystem::path& install_dir) {
    const std::filesystem::path partner = install_dir / "properties" / "partner.xml";
    return std::filesystem::is_regular_file(partner) &&
           fs::read_file(partner).find(kVistaCompliant) != std::string::npos;
}

} // namespace fumarole::launch
