#pragma once

#include <stdexcept>
#include <string>

namespace fumarole::account {

// Steam refused a logon, with its EResult.
class LogonRefused : public std::runtime_error {
  public:
    LogonRefused(int eresult, int extended);
    int eresult() const {
        return eresult_;
    }

  private:
    int eresult_;
};

// Steam refuses the stored sign-in for a while, as it does after many logons: waiting helps,
// signing in again does not.
class SignInsRefused : public std::runtime_error {
  public:
    SignInsRefused();
};

// The stored sign-in is of no more use, and only signing in again helps.
class SignInEnded : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// Throws `LogonRefused` unless a logon response's `eresult` accepts it.
void check_logon(int eresult, int extended);

} // namespace fumarole::account
