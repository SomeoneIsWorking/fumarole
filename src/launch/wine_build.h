#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace fumarole::launch {

// What a Wine build brings, read from its files beside `wine`, without starting it.

// The build's own copy of a Windows system file for `processor` (`aarch64`, `x86_64` or `i386`);
// empty when it is not where builds have them.
std::filesystem::path builtin_file(const std::filesystem::path& wine, const std::string& processor,
                                   const std::string& name);

// Whether setting up a prefix finds a Mono of the version this build wants: its own, one of the
// places its mscoree.dll names, or an installer Wine downloaded before into `cache`. Without one
// Wine opens a window that offers the download, and waits for its answer.
bool finds_mono(const std::filesystem::path& wine, const std::filesystem::path& cache);

} // namespace fumarole::launch
