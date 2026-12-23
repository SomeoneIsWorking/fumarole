// What the stored sign-in's own expiry and a refused logon mean, with made-up tokens and times.
#include "account/logon_refusal.h"
#include "account/refresh_token.h"
#include "account/stored_sign_in.h"
#include "account/token_store.h"
#include "cm/emsg.h"

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fumarole::account {

namespace {

using std::chrono::sys_seconds;
using namespace std::chrono_literals;

// {"alg":"none"}.{"iss":"made-up","exp":1800000000}.sig
constexpr const char* kTokenUntil1800000000 =
    "eyJhbGciOiJub25lIn0.eyJpc3MiOiJtYWRlLXVwIiwiZXhwIjoxODAwMDAwMDAwfQ.c2ln";
constexpr sys_seconds kExpiry{1800000000s};
constexpr sys_seconds kNow{1790000000s};

enum class Answer { Usable, Refused, RefusedForNow, Ended };

template <class Step> Answer answer_of(Step step) {
    try {
        step();
    } catch (const SignInsRefused&) {
        return Answer::RefusedForNow;
    } catch (const SignInEnded&) {
        return Answer::Ended;
    } catch (const LogonRefused&) {
        return Answer::Refused;
    }
    return Answer::Usable;
}

std::string contents(const std::filesystem::path& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

class Checks {
  public:
    void expect(bool holds, const char* what) {
        if (!holds) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed_;
        }
    }
    int failed() const {
        return failed_;
    }

  private:
    int failed_ = 0;
};

void check_expiry(Checks& checks) {
    checks.expect(refresh_token_expiry(kTokenUntil1800000000) == kExpiry, "a token's own expiry");
    checks.expect(!refresh_token_expiry("made-up"), "a token that is no JWT names no expiry");
    checks.expect(!refresh_token_expiry("a.!!.c"), "claims that are not base64url name none");
    checks.expect(!refresh_token_expiry("e30.e30.c2ln"), "claims without exp name none");
}

void check_stored(Checks& checks, const std::filesystem::path& dir) {
    const TokenStore store(dir);
    store.save({"player", 7, kTokenUntil1800000000});
    const std::string kept = contents(store.path());
    const auto use_at = [&dir](sys_seconds at) {
        return answer_of([&] {
            static_cast<void>(StoredSignIn(dir, at));
        });
    };
    checks.expect(use_at(kExpiry - 1s) == Answer::Usable, "usable until it runs out");
    checks.expect(use_at(kExpiry) == Answer::Ended, "ended once it ran out");

    const StoredSignIn sign_in(dir, kNow);
    const auto refuse_at = [&sign_in](sys_seconds at, int eresult = cm::kResultInvalidPassword) {
        return answer_of([&] {
            sign_in.refused(LogonRefused(eresult, 0), at);
        });
    };
    checks.expect(refuse_at(kNow, cm::kResultAccessDenied) == Answer::Refused &&
                      !store.refused_since(),
                  "another refusal is no wait and starts none");
    checks.expect(refuse_at(kNow) == Answer::RefusedForNow, "the first refusal is a wait");
    checks.expect(refuse_at(kNow + 24h - 1s) == Answer::RefusedForNow, "a wait for a day");
    checks.expect(store.refused_since() == kNow, "counted from the first refusal");
    checks.expect(refuse_at(kNow + 24h) == Answer::Ended, "after a day, sign in again");
    checks.expect(contents(store.path()) == kept, "refusals leave the stored sign-in as it was");

    sign_in.accepted();
    checks.expect(refuse_at(kNow + 25h) == Answer::RefusedForNow,
                  "an accepted logon starts the count anew");
    checks.expect(refuse_at(kNow) == Answer::RefusedForNow && store.refused_since() == kNow,
                  "a first refusal in the future is counted from now");
    store.save({"player", 7, kTokenUntil1800000000});
    checks.expect(!store.refused_since(), "a new sign-in was refused by no one");
}

int run(const std::filesystem::path& scratch) {
    Checks checks;
    check_expiry(checks);
    check_stored(checks, scratch);
    checks.expect(answer_of([] {
                      check_logon(cm::kResultInvalidPassword, 0);
                  }) == Answer::Refused,
                  "a sign-in that is not stored is refused, with no wait");
    checks.expect(answer_of([] {
                      check_logon(cm::kResultOk, 0);
                  }) == Answer::Usable,
                  "an accepted logon throws nothing");
    return checks.failed() == 0 ? 0 : 1;
}

} // namespace

} // namespace fumarole::account

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: logon_refusal_test SCRATCH_DIR\n");
        return 2;
    }
    try {
        return fumarole::account::run(argv[1]);
    } catch (const std::exception& failure) {
        std::fprintf(stderr, "FAILED: %s\n", failure.what());
        return 1;
    }
}
