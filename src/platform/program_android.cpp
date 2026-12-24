#include "platform/program.h"

#include <unistd.h>

#include <cerrno>

namespace fumarole::platform {

namespace {

constexpr const char* kLinker = "/system/bin/linker64";

} // namespace

// An app that targets Android 10 or later may map its data files as code but not execute them, so
// the system's linker is executed instead and loads the program.
void Program::exec() const {
    ::execv(argv_[1], argv_.data() + 1);
    if (errno == EACCES) {
        ::execv(kLinker, argv_.data());
    }
}

} // namespace fumarole::platform
