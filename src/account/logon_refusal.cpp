#include "account/logon_refusal.h"

#include "account/token_store.h"
#include "cm/emsg.h"

#include <lucent/log.h>

#include <string>

namespace fumarole::account {

SignInsRefused::SignInsRefused()
    : LogonRefused("Steam is refusing sign-ins for now. Try again later.") {
}

void check_logon(int eresult, int extended, const StoredAccount& account) {
    if (eresult == cm::kResultOk) {
        return;
    }
    if (eresult == cm::kResultInvalidPassword && account.accepted) {
        lucent::warn("session", "logon of the stored sign-in refused with EResult {} (extended {})",
                     eresult, extended);
        throw SignInsRefused();
    }
    throw LogonRefused("logon refused with EResult " + std::to_string(eresult) + " (extended " +
                       std::to_string(extended) + ")");
}

} // namespace fumarole::account
