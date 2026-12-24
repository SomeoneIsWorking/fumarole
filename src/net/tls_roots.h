#pragma once

namespace fumarole::net {

// Points a curl easy handle at the system's root certificates, where the place built into libcurl
// is not theirs (tls_roots_default.cpp, tls_roots_android.cpp).
void use_system_roots(void* curl);

} // namespace fumarole::net
