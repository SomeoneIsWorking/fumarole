#include "net/tls_roots.h"

namespace fumarole::net {

// libcurl is built with the system's place.
void use_system_roots(void* /*curl*/) {
}

} // namespace fumarole::net
