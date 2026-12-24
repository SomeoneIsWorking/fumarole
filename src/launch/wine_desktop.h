#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace fumarole::launch {

// A Wine virtual desktop, `NAME[,WIDTHxHEIGHT[,DRIVER]]` as Wine's explorer takes it. Explorer
// splits its option from the program to start at the first space.
bool is_desktop_spec(std::string_view spec);

// The Windows command that opens the desktop and runs `command` in it. Explorer hands the rest of
// its command line on unread, and exits, always with 0, once the desktop's last program is gone.
std::vector<std::string> in_wine_desktop(std::string_view spec, std::vector<std::string> command);

} // namespace fumarole::launch
