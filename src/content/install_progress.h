#pragma once

#include <cstdint>
#include <functional>

namespace fumarole::content {

// Where an install or a move is: bytes of the app in place, kept ones included.
struct InstallProgress {
    std::uint32_t app_id = 0;
    std::uint64_t bytes_done = 0;
    std::uint64_t bytes_total = 0;
    double bytes_per_second = 0;
};

// Called about once a second.
using ReportProgress = std::function<void(const InstallProgress&)>;

} // namespace fumarole::content
