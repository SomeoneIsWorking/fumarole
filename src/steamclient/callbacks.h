#pragma once

#include "steamclient/steam_types.h"

#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>

namespace fumarole::steamclient {

// The callback queue and API call results a game pumps through Steam_BGetCallback,
// Steam_GetAPICallResult and ISteamUtils. Posting is safe from any thread.
class Callbacks {
  public:
    explicit Callbacks(HSteamUser user) : user_(user) {
    }

    void post(int callback, std::string payload);
    template <class Payload> void post(int callback, const Payload& payload) {
        post(callback, std::string(reinterpret_cast<const char*>(&payload), sizeof payload));
    }

    SteamAPICall start_call();
    // Stores the call's result and posts SteamAPICallCompleted_t.
    void complete_call(SteamAPICall call, int callback, std::string payload);
    template <class Payload>
    void complete_call(SteamAPICall call, int callback, const Payload& payload) {
        complete_call(call, callback,
                      std::string(reinterpret_cast<const char*>(&payload), sizeof payload));
    }

    // Steam_BGetCallback / Steam_FreeLastCallback: the oldest callback stays valid until freed.
    bool next(CallbackMsg* out);
    void free_last();

    bool call_completed(SteamAPICall call, bool* failed);
    int call_failure(SteamAPICall call);
    // Copies a completed call's result once; false if unknown, pending or of another callback.
    bool call_result(SteamAPICall call, void* out, int size, int callback, bool* failed);

  private:
    struct Result {
        bool done = false;
        int callback = 0;
        std::string payload;
    };
    struct Pending {
        int callback = 0;
        std::string payload;
    };

    HSteamUser user_;
    std::mutex mutex_;
    std::deque<Pending> queue_;
    Pending current_;
    bool holding_ = false;
    std::map<SteamAPICall, Result> calls_;
    SteamAPICall next_call_ = 1;
};

} // namespace fumarole::steamclient
