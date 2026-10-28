#pragma once

#include "steamclient/interface_spec.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

namespace fumarole::steamclient {

// Methods a game called that fumarole does not serve: logged on first call, counted, and listed
// again when the game shuts the client down.
class GapLog {
  public:
    void record(const InterfaceSpec& spec, std::size_t slot);
    void summarize();

  private:
    std::mutex mutex_;
    std::map<std::pair<std::string_view, std::string_view>, std::uint64_t> calls_;
};

} // namespace fumarole::steamclient
