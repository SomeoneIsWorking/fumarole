#include "fs/atomic_file.h"

#ifdef _WIN32
#include <windows.h>

#include <fstream>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#endif

#include <stdexcept>
#include <string>

namespace fumarole::fs {

#ifdef _WIN32

void write_file_atomically(const std::filesystem::path& path, std::string_view bytes,
                           std::filesystem::perms /*mode*/) {
    std::filesystem::path temp = path;
    temp += ".new";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.flush();
        if (!out) {
            std::filesystem::remove(temp);
            throw std::runtime_error("cannot write " + temp.string());
        }
    }
    if (MoveFileExW(temp.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        std::filesystem::remove(temp);
        throw std::runtime_error("cannot write " + path.string());
    }
}

#else

void write_file_atomically(const std::filesystem::path& path, std::string_view bytes,
                           std::filesystem::perms mode) {
    auto bits = static_cast<mode_t>(mode);
    std::filesystem::path temp = path;
    temp += ".new";
    int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, bits);
    if (fd < 0) {
        throw std::runtime_error("cannot write " + temp.string() + ": " + std::strerror(errno));
    }
    bool ok = ::fchmod(fd, bits) == 0 &&
              ::write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size()) &&
              ::fsync(fd) == 0;
    ::close(fd);
    if (!ok || ::rename(temp.c_str(), path.c_str()) != 0) {
        std::filesystem::remove(temp);
        throw std::runtime_error("cannot write " + path.string());
    }
}

#endif

} // namespace fumarole::fs
