#include "fs/relative_path.h"

#include <stdexcept>
#include <string>

namespace fumarole::fs {

std::filesystem::path relative_path(std::string_view name) {
    std::filesystem::path path;
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = name.find_first_of("\\/", start);
        if (end == std::string_view::npos) {
            end = name.size();
        }
        std::string_view part = name.substr(start, end - start);
        if (part == "..") {
            throw std::runtime_error("name leaves its directory: " + std::string(name));
        }
        if (!part.empty() && part != ".") {
            path /= std::string(part);
        } else if (part.empty() && start == 0 && end < name.size()) {
            throw std::runtime_error("name is absolute: " + std::string(name));
        }
        start = end + 1;
    }
    if (path.empty()) {
        throw std::runtime_error("name is empty");
    }
    return path;
}

} // namespace fumarole::fs
