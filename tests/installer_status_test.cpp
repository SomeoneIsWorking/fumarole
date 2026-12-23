// Which exit codes of a redistributable's installer let the game start.
#include "launcher/installer_status.h"

#include <cstdint>
#include <cstdio>

int main() {
    using fumarole::launcher::left_installed;
    int failed = 0;
    for (const std::uint32_t status : {0U, 1638U, 1641U, 3010U}) {
        if (!left_installed(status)) {
            std::fprintf(stderr, "FAILED: %u does not count as installed\n", status);
            ++failed;
        }
    }
    // Failed, cancelled, another install running, DXSETUP's -9.
    for (const std::uint32_t status : {1U, 1602U, 1603U, 1618U, 4294967287U}) {
        if (left_installed(status)) {
            std::fprintf(stderr, "FAILED: %u counts as installed\n", status);
            ++failed;
        }
    }
    return failed == 0 ? 0 : 1;
}
