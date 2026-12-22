# A free app with no licence on the account is refused

Status: open. Fixed in the code 2026-12-22, not yet run against Steam.

Found 2026-12-19 on the Ally through openSU: updating DELTARUNE (Chapter 1 & 2 DEMO), 1690940, ended
with `app 1690940 is not owned by this account`.

Cause: `Installer::install` (`src/content/installer.cpp`) checked the account's licence list only. The
Steam client asks for a free licence (`ClientRequestFreeLicense`) before it installs a free app, and
fumarole never did.

Fix: `account::Licences::obtain` asks for the free licence when the account has none for the app, and
reads the licence list Steam sends after granting it. An app that is not free is refused with `is not
owned by this account and is not free`.

To prove: `fumarole install 1690940 --os windows --path <empty folder>` with an account that has no
licence for it logs `free licence for app 1690940: granted` and installs. It adds the demo to the
account.
