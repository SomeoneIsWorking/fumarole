#pragma once

#include "account/token_store.h"

namespace fumarole::cli {

// The stored account; throws, telling the user to sign in, when there is none.
account::StoredAccount stored_or_throw(const account::TokenStore& store);

} // namespace fumarole::cli
