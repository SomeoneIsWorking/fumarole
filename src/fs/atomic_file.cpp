#include "fs/atomic_file.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>

namespace fumarole::fs {

void write_file_atomically(const std::filesystem::path& path, std::string_view bytes, mode_t mode) {
    std::filesystem::path temp = path;
    temp += ".new";
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (fd < 0) {
        throw std::runtime_error("cannot write " + temp.string() + ": " + std::strerror(errno));
    }
    bool ok = ::fchmod(fd, mode) == 0 &&
              ::write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size()) &&
              ::fsync(fd) == 0;
    ::close(fd);
    if (!ok || ::rename(temp.c_str(), path.c_str()) != 0) {
        std::filesystem::remove(temp);
        throw std::runtime_error("cannot write " + path.string());
    }
}

} // namespace fumarole::fs
