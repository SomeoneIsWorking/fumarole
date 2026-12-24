# The library comes back with 45 games of 409

Status: fixed.

Reported 2026-12-24 on the tablet: installing Zuma's Revenge from openSU failed with "Steam is not running", since fumarole's
list no longer held the game. A start of Hades failed the same day with "Steam returned no app info for 1145360". On
Fedora `fumarole library --json` listed 0 to 4 games.

## Cause and fix

`ProductInfo::apps` took the app info only from the CM's PICS answer. Steam now leaves the text out of that answer for
most apps (969 of 997 asked), giving just the version's SHA-1 and size, and every app without its text was dropped
silently. The text is on Steam's web host, `https://clientconfig.akamai.steamstatic.com/appinfo/<app>/sha/<sha>.txt.gz`;
the SHA-1 is of the text without its closing NUL.

Fixed 2026-12-24: `ProductInfo::apps` asks for versions first, reads the texts it kept from `<data>/appinfo`
(`AppInfoStore`), asks the CM for the rest, and takes those still without a text from the web host, checked against their
SHA-1. A host that cannot be asked is an error, never a shorter list. An app the host answers 404 for stays absent, as an
app whose token Steam denies does. Fedora, 997 apps: 35 s the first time, 3 s after.
