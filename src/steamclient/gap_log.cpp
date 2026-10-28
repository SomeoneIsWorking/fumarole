#include "steamclient/gap_log.h"

#include <lucent/log.h>

namespace fumarole::steamclient {

void GapLog::record(const InterfaceSpec& spec, std::size_t slot) {
    std::string_view method = spec.slots[slot].method;
    std::uint64_t count = 0;
    {
        std::lock_guard lock(mutex_);
        count = ++calls_[{spec.version, method}];
    }
    if (count == 1) {
        lucent::warn("steamclient", "not served: {}::{} ({}), answered 0/false/null", spec.family,
                     method, spec.version);
    }
}

void GapLog::summarize() {
    std::lock_guard lock(mutex_);
    for (const auto& [key, count] : calls_) {
        lucent::info("steamclient", "not served this run: {}::{} called {} times", key.first,
                     key.second, count);
    }
}

} // namespace fumarole::steamclient
