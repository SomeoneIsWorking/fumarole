#include "steamclient/callbacks.h"

#include <lucent/log.h>

#include <algorithm>
#include <cstring>

namespace fumarole::steamclient {

void Callbacks::post(int callback, std::string payload) {
    lucent::info("steamclient", "callback {} posted, {} bytes", callback, payload.size());
    std::lock_guard lock(mutex_);
    queue_.push_back({callback, std::move(payload)});
}

SteamAPICall Callbacks::start_call() {
    std::lock_guard lock(mutex_);
    SteamAPICall call = next_call_++;
    calls_[call] = Result{};
    lucent::info("steamclient", "API call {} started", call);
    return call;
}

void Callbacks::complete_call(SteamAPICall call, int callback, std::string payload) {
    SteamApiCallCompletedPayload completed{call, callback,
                                           static_cast<std::uint32_t>(payload.size())};
    {
        std::lock_guard lock(mutex_);
        Result& result = calls_[call];
        result.done = true;
        result.callback = callback;
        result.payload = std::move(payload);
    }
    post(kSteamApiCallCompleted, completed);
}

bool Callbacks::next(CallbackMsg* out) {
    std::lock_guard lock(mutex_);
    if (holding_ || queue_.empty()) {
        return false;
    }
    current_ = std::move(queue_.front());
    queue_.pop_front();
    holding_ = true;
    out->user = user_;
    out->callback = current_.callback;
    out->param = reinterpret_cast<std::uint8_t*>(current_.payload.data());
    out->param_size = static_cast<std::int32_t>(current_.payload.size());
    return true;
}

void Callbacks::free_last() {
    std::lock_guard lock(mutex_);
    holding_ = false;
    current_ = Pending{};
}

bool Callbacks::call_completed(SteamAPICall call, bool* failed) {
    std::lock_guard lock(mutex_);
    auto found = calls_.find(call);
    if (failed != nullptr) {
        *failed = found == calls_.end();
    }
    return found != calls_.end() && found->second.done;
}

int Callbacks::call_failure(SteamAPICall call) {
    std::lock_guard lock(mutex_);
    return calls_.contains(call) ? kCallFailureNone : kCallFailureInvalidHandle;
}

bool Callbacks::call_result(SteamAPICall call, void* out, int size, int callback, bool* failed) {
    std::lock_guard lock(mutex_);
    auto found = calls_.find(call);
    bool pending = found != calls_.end() && !found->second.done;
    if (found == calls_.end() || pending || found->second.callback != callback || size <= 0) {
        if (found != calls_.end() && !pending) {
            lucent::warn("steamclient",
                         "API call {} asked as callback {} ({} bytes), holds {} ({} bytes)", call,
                         callback, size, found->second.callback, found->second.payload.size());
        }
        if (failed != nullptr) {
            *failed = !pending;
        }
        return false;
    }
    // A callback's struct only ever grew at its end: a game built on an older SDK reads its part.
    std::memcpy(out, found->second.payload.data(),
                std::min(found->second.payload.size(), static_cast<std::size_t>(size)));
    lucent::info("steamclient", "API call {} result {} taken by the game", call, callback);
    if (failed != nullptr) {
        *failed = false;
    }
    calls_.erase(found);
    return true;
}

} // namespace fumarole::steamclient
