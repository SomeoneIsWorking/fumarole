#pragma once

#include "launcher/owned_handle.h"

#include <windows.h>

#include <thread>

namespace fumarole::launcher {

// The Steam client's side of the start check in games with Valve's Custom Executable Generation:
// the game writes a request into shared memory, and goes on once the client has set the event the
// request names. The request holds no licence: whoever serves this has checked that first. The
// protocol is the one Proton's steam.exe serves (steam_helper, steam_drm_thread). Every channel in
// a prefix shares the same named objects, so each answers only the processes of its own launch and
// hands another's request on.
class StartChannel {
  public:
    // Serves the processes in `job` until this object goes; one that cannot open its objects
    // reports it and serves nothing.
    explicit StartChannel(HANDLE job);
    ~StartChannel();
    StartChannel(const StartChannel&) = delete;
    StartChannel& operator=(const StartChannel&) = delete;

  private:
    void serve() const;
    // Whether the request is dealt with; false when it is another launch's.
    bool answer() const;
    bool is_own(DWORD pid) const;

    HANDLE job_;
    OwnedHandle written_;
    OwnedHandle free_;
    OwnedHandle memory_;
    OwnedHandle stop_;
    std::thread server_;
};

} // namespace fumarole::launcher
