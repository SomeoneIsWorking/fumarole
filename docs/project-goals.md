# Project goals

fumarole is an open replacement for Valve's `steamclient` that a Steamworks game loads in process.

Success means:
- A Steamworks game from the user's library runs with Valve's client not running, signed in to the
  user's real account through fumarole.
- Every licence answer is honest: ownership from the account's licence list on Steam's servers;
  app ownership, encrypted app and auth session tickets requested from Steam's servers. An unowned
  app fails as it does under Steam.
- A CLI with Legendary's command shape (`auth`, `list`, `install`, `update`, `verify`,
  `uninstall`, `launch`, JSON output) so openSU can drive it.

- macOS first: Steam on macOS has no Proton, so a Windows game from the user's library installs
  through fumarole's `install` (Windows depots) and runs under Wine on macOS with fumarole's
  Windows `steamclient` in process. openSU's macOS build drives it (user, 2026-10-28: "I'm asking
  fumarole mainly for macOS maybe because macOS Steam has no proton").
- Fewer intrusions from Valve's client on every OS: no client window, update prompt, overlay or
  focus steal around an openSU launch (user, 2026-10-28: "so we get less intrusions from Steam
  Client").
- General, never per title (user, 2026-12-05): "Look I'm trying to make macOS + Android, x64 +
  arm64 Steam + Proton etc etc etc so no work should be specific to Dust, I only downloaded it on
  macOS to test fumarole + proton". Targets: macOS and Android hosts, x64 and arm64, Steam games
  through Proton-style Wine runners. A test game (Dust) proves a mechanism; it never shapes one,
  and no code, rule or fix is keyed to one title.

- SteamStub strong-mode games run through fumarole itself, a priority (user, 2026-12-16, Fedora,
  via the coordinator): Devil May Cry 5 must reach its title screen backed by fumarole, not by
  running Valve's Steam client as a workaround. The honest route is to let the DRM run and pass it
  by loading Valve's own signed `steamclient64.dll` with fumarole answering through it
  (`docs/plans/steamstub-signed-shell.md`), never the Steam client as master and never steamwebhelper.

Non-goals:
- Emulation. Never answer "owned" or make up a ticket. No Goldberg code or design.
- Vendoring the Steamworks SDK headers (licence forbids redistribution).
- Changing the user's Steam install, settings or downloads.
