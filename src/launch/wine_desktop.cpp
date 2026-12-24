#include "launch/wine_desktop.h"

namespace fumarole::launch {

namespace {

constexpr const char* kExplorer = "C:\\windows\\system32\\explorer.exe";

} // namespace

bool is_desktop_spec(std::string_view spec) {
    return !spec.empty() && spec.front() != ',' && spec.find_first_of(" \t\r\n\"") == spec.npos;
}

std::vector<std::string> in_wine_desktop(std::string_view spec, std::vector<std::string> command) {
    command.insert(command.begin(), {kExplorer, "/desktop=" + std::string(spec)});
    return command;
}

} // namespace fumarole::launch
