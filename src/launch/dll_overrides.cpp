#include "launch/dll_overrides.h"

namespace fumarole::launch {

std::string with_dll_overrides(std::string_view overrides, std::string_view added) {
    std::string joined(overrides);
    if (!joined.empty() && !joined.ends_with(';')) {
        joined += ';';
    }
    joined += added;
    return joined;
}

} // namespace fumarole::launch
