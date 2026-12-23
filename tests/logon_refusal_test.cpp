// What a refused logon means for a stored sign-in and for a new one, with a made-up account.
#include "account/logon_refusal.h"
#include "account/token_store.h"
#include "cm/emsg.h"

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fumarole::account {

namespace {

enum class Answer { Accepted, Refused, RefusedForNow };

Answer answer_to(int eresult, const StoredAccount& account) {
    try {
        check_logon(eresult, 0, account);
    } catch (const SignInsRefused&) {
        return Answer::RefusedForNow;
    } catch (const LogonRefused&) {
        return Answer::Refused;
    }
    return Answer::Accepted;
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

int run(const std::filesystem::path& scratch) {
    Checks checks;
    const StoredAccount given =
        account_from_json(R"({"account_name":"player","steam_id":"7","refresh_token":"made-up"})");
    checks.expect(answer_to(cm::kResultOk, given) == Answer::Accepted, "a new sign-in accepted");
    checks.expect(answer_to(cm::kResultInvalidPassword, given) == Answer::Refused,
                  "a new sign-in Steam never accepted is refused");

    const TokenStore store(scratch);
    store.save(given);
    const std::string kept = contents(store.path());
    const StoredAccount stored = store.load().value();
    checks.expect(answer_to(cm::kResultOk, stored) == Answer::Accepted, "a stored one accepted");
    checks.expect(answer_to(cm::kResultInvalidPassword, stored) == Answer::RefusedForNow,
                  "a stored sign-in is refused for now");
    checks.expect(answer_to(cm::kResultAccessDenied, stored) == Answer::Refused,
                  "another refusal of a stored sign-in is no wait");
    checks.expect(!kept.empty() && contents(store.path()) == kept,
                  "a refusal leaves the stored sign-in as it was");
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
