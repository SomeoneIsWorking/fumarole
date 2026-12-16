#include "cli/signed_in_account.h"

#include <stdexcept>

namespace fumarole::cli {

account::StoredAccount stored_or_throw(const account::TokenStore& store) {
    auto account = store.load();
    if (!account) {
        throw std::runtime_error("not signed in; run `fumarole auth` first");
    }
    return *account;
}

} // namespace fumarole::cli
