#pragma once

#include "content/install_store.h"

#include <cstdint>
#include <string>
#include <vector>

namespace fumarole::content {

struct VerifyReport {
    std::size_t files = 0;
    std::uint64_t bytes = 0;
    // Install-relative paths.
    std::vector<std::string> missing;
    std::vector<std::string> wrong;
    double seconds = 0;

    bool ok() const {
        return missing.empty() && wrong.empty();
    }
};

// `fumarole verify`: checks an installed app against its recorded manifests: every directory and
// symlink exists, every file has the manifest size and SHA-1.
class Verifier {
  public:
    explicit Verifier(const InstallStore& store) : store_(store) {
    }

    VerifyReport verify(const InstallRecord& record) const;

  private:
    const InstallStore& store_;
};

} // namespace fumarole::content
