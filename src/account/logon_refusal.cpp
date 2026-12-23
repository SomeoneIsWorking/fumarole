#include "account/logon_refusal.h"

#include "cm/emsg.h"

namespace fumarole::account {

LogonRefused::LogonRefused(int eresult, int extended)
    : std::runtime_error("logon refused with EResult " + std::to_string(eresult) + " (extended " +
                         std::to_string(extended) + ")"),
      eresult_(eresult) {
}

SignInsRefused::SignInsRefused()
    : std::runtime_error("Steam is refusing sign-ins for now. Try again later.") {
}

void check_logon(int eresult, int extended) {
    if (eresult != cm::kResultOk) {
        throw LogonRefused(eresult, extended);
    }
}

} // namespace fumarole::account
