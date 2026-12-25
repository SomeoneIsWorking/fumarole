#include "platform/program.h"

#include <unistd.h>

namespace fumarole::platform {

void Program::exec() const {
    ::execve(argv_[1], argv_.data() + 1, envp_.data());
}

} // namespace fumarole::platform
