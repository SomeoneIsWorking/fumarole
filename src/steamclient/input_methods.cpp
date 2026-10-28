#include "steamclient/client.h"
#include "steamclient/served.h"

// ISteamController and ISteamInput: fumarole has no Steam Input; games read controllers through
// the OS, so a frame has nothing to poll.
namespace fumarole::steamclient {

namespace {

void FUMAROLE_THISCALL controller_run_frame(Interface* /*self*/) {
}

void FUMAROLE_THISCALL input_run_frame(Interface* /*self*/, bool /*reserved*/) {
}

} // namespace

std::vector<ServedMethod> controller_methods() {
    return {
        serve("RunFrame", &controller_run_frame),
    };
}

std::vector<ServedMethod> input_methods() {
    return {
        serve("RunFrame", &input_run_frame),
    };
}

} // namespace fumarole::steamclient
