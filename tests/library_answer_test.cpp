// What a refused or limited answer from Steam does to the library: an error, never a shorter list.
#include "account/licences.h"
#include "account/pics_answer.h"
#include "cm/client.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace fumarole::account {

namespace {

class Checks {
  public:
    void expect(bool met, const char* what) {
        if (!met) {
            std::fprintf(stderr, "FAILED: %s\n", what);
            ++failed_;
        }
    }
    template <class Step> void expect_error(Step step, const char* what) {
        try {
            step();
        } catch (const std::runtime_error&) {
            return;
        }
        expect(false, what);
    }
    int result() const {
        return failed_ == 0 ? 0 : 1;
    }

  private:
    int failed_ = 0;
};

// A change number, then the binary KeyValues {"7": {"appids": {"0": int32 48000}}}.
std::string package_buffer() {
    using namespace std::string_literals;
    return "\1\0\0\0"s + "\0007\0"s + "\0appids\0"s + "\0020\0\x80\xbb\0\0"s + "\x08\x08\x08"s;
}

void check_jobs(Checks& checks) {
    cm::Job refused;
    refused.deliver({cm::EMsg::DestJobFailed, {}, {}});
    checks.expect_error(
        [&] {
            refused.next(std::chrono::milliseconds(0));
        },
        "a request Steam could not serve is an error, not an empty answer");
    cm::Job served;
    served.deliver({cm::EMsg::ClientPICSProductInfoResponse, {}, "x"});
    checks.expect(served.next(std::chrono::milliseconds(0)).body == "x", "an answer is delivered");
}

void check_licences(Checks& checks) {
    CMsgClientLicenseList list;
    checks.expect_error(
        [&] {
            active_packages(list);
        },
        "a licence list without licences is an error");
    list.add_licenses()->set_package_id(7);
    auto* expired = list.add_licenses();
    expired->set_package_id(8);
    expired->set_flags(0x08U);
    const auto packages = active_packages(list);
    checks.expect(packages.size() == 1 && packages.front().package_id == 7,
                  "only active licences count");
}

void check_packages(Checks& checks) {
    constexpr std::array<std::uint32_t, 1> kAsked{7};
    checks.expect_error(
        [&] {
            package_infos(PicsAnswer(1), kAsked);
        },
        "an answer without the packages asked for is an error");

    PicsAnswer answer(1);
    auto* package = answer.front().add_packages();
    package->set_packageid(7);
    checks.expect_error(
        [&] {
            package_infos(answer, kAsked);
        },
        "a package named without its info is an error");

    package->set_buffer(package_buffer());
    const auto infos = package_infos(answer, kAsked);
    checks.expect(infos.contains(7) && infos.at(7).text("appids/0") == "48000",
                  "a package's info is read");

    PicsAnswer unknown(2);
    unknown.back().add_unknown_packageids(7);
    checks.expect(package_infos(unknown, kAsked).empty(),
                  "a package Steam does not know is absent");
}

void check_apps(Checks& checks) {
    constexpr std::array<std::uint32_t, 2> kAsked{10, 20};
    PicsAnswer answer(2);
    answer.front().add_apps()->set_appid(10);
    checks.expect_error(
        [&] {
            check_names_apps(answer, kAsked);
        },
        "an answer that leaves out an app is an error");
    answer.back().add_unknown_appids(20);
    check_names_apps(answer, kAsked);
}

} // namespace

} // namespace fumarole::account

int main() {
    fumarole::account::Checks checks;
    fumarole::account::check_jobs(checks);
    fumarole::account::check_licences(checks);
    fumarole::account::check_packages(checks);
    fumarole::account::check_apps(checks);
    return checks.result();
}
