#include "fs/read_file.h"

#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fumarole::fs {

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace fumarole::fs
