#pragma once

#include <stdexcept>

namespace fumarole::account {

struct StoredAccount;

// Steam refused a logon.
class LogonRefused : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// Steam refused a sign-in it accepted before, as it does for a while after many logons: waiting
// helps, signing in again does not.
class SignInsRefused : public LogonRefused {
  public:
    SignInsRefused();
};

// Throws what a logon response with `eresult` means for `account`; nothing when Steam accepted it.
void check_logon(int eresult, int extended, const StoredAccount& account);

} // namespace fumarole::account
