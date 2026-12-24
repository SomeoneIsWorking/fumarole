#include "platform/program.h"

#include <unistd.h>

namespace fumarole::platform {

void Program::exec() const {
    ::execv(argv_[1], argv_.data() + 1);
}

} // namespace fumarole::platform
