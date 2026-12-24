#pragma once

#include <optional>
#include <string>

namespace fumarole::launcher {

// The .NET Framework a redistributable installs, from its `hasrunkey`
// (`...\CommonRedist\.NET\4.6.2`).
struct DotnetVersion {
    int major = 0;
    int minor = 0;
    int patch = 0;
};
std::optional<DotnetVersion> dotnet_version(const std::wstring& hasrunkey);

// Whether the installer lays down mscoree.dll itself: 4.0 and older do, given Windows XP, so they
// can replace wine-mono. Later ones leave it to Windows 7 and to an installed 4.0.
bool lays_mscoree(DotnetVersion version);

// Whether Microsoft's .NET runtime is in place: a mscoree.dll in the system directory that is not
// Wine's placeholder.
bool microsoft_mscoree_installed();

// Whether .NET Framework `version` is missing under Wine whatever its `hasrunkey` says: a Proton
// runner's wine.inf writes that key for every version, for wine-mono, whenever it updates the
// prefix. Beside Microsoft's runtime a later version counts by the release its installer
// registered; without it wine-mono stands in for one.
bool dotnet_missing(DotnetVersion version);

// Readies a Wine prefix for Microsoft's .NET Framework installer, as Windows would be: wine-mono's
// MSI products removed (they register .NET 4, so the installer would install nothing), the
// `hasrunkey` keys Proton wrote for what wine-mono stood in for removed, Wine's placeholder
// mscoree.dll deleted and mscoree set native (Wine's builtin shim loads wine-mono). Returns false
// with the reason reported when a step fails.
bool prepare_for_dotnet();

// While alive, Wine reports the Windows a .NET installer of `version` installs on as winetricks
// does: XP (64-bit in a 64-bit prefix) where it lays down mscoree.dll, else Windows 7, since later
// ones take Windows 10 to ship them already. The previous setting comes back when it ends.
class DotnetWindowsScope {
  public:
    explicit DotnetWindowsScope(DotnetVersion version);
    ~DotnetWindowsScope();
    DotnetWindowsScope(const DotnetWindowsScope&) = delete;
    DotnetWindowsScope& operator=(const DotnetWindowsScope&) = delete;

  private:
    std::optional<std::wstring> previous_;
};

} // namespace fumarole::launcher
