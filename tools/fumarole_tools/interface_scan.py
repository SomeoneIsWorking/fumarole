"""Interface versions installed Windows games ask for that fumarole's steamclient does not serve.

Takes every install `fumarole updates --json` reports (fumarole's and the desktop Steam client's,
so it signs in), reads each game's `steam_api.dll`/`steam_api64.dll` and every other .dll or .exe
that names `steam_api` (wrappers such as SteamworksNative.dll, CSteamworks.dll or a .NET
Steamworks assembly; Valve's own steamclient lists what it serves and is skipped), and collects
their interface version strings (`flat_api.named_versions`, ASCII and UTF-16). The versions
served are the ones named in the built steamclient.dll, whose vtable table holds each served
version's string. A version Valve's own steamclient.dll no longer serves is not a gap.

Prints one line per game with a gap: `<appid>\t<name>\t<version> (<file>), ...`, then the union of
missing versions. Exits 1 when any game has a gap, 0 when none does.

Usage: interface_scan.py [--steamclient DLL] [--json]
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

from tools.fumarole_tools.flat_api import named_versions, stem, version_strings

ROOT = Path(__file__).resolve().parents[2]
FUMAROLE = ROOT / "build" / "agent" / "src" / "fumarole"
STEAMCLIENT = ROOT / "build" / "agent" / "src" / "windows" / "steamclient.dll"
STEAM_API_NAMES = {"steam_api.dll", "steam_api64.dll"}
# A flat-API family's method exports and accessors (SteamAPI_ISteamUGC_..., SteamAPI_SteamUGC_v015).
FLAT_FAMILY = re.compile(rb"SteamAPI_I?Steam([A-Za-z]+?)(?:_v\d{3}|_[A-Z])")
# Valve's own client names every version it serves, not ones a game asks for.
VALVE_CLIENT_NAMES = {"steamclient.dll", "steamclient64.dll"}
# Versions absent from the adapter tables of Valve's steamclient.dll (appid 1007, 2026-12-23): a
# game asking for one gets null from Steam as well.
RETIRED_BY_VALVE = {"SteamContentServer002", "STEAMTV_INTERFACE_V001"}


def windows_installs() -> list[dict]:
    result = subprocess.run([str(FUMAROLE), "updates", "--json"], capture_output=True, text=True,
                            check=True)
    return [install for install in json.loads(result.stdout) if install["os"] == "windows"]


def requested_versions(folder: Path) -> dict[str, list[str]]:
    """Each interface version the game's Steam code can ask for, with the files naming it.

    A wrapper (a .NET Steamworks assembly) lists every version of its own SDK, also families the
    game's flat-API steam_api has no accessor or method export for, which the game therefore never
    reaches; those are left out.
    """
    from_steam_api: dict[str, list[str]] = {}
    from_wrappers: dict[str, list[str]] = {}
    exported: set[str] = set()
    for path in sorted(folder.rglob("*")):
        if (path.suffix.lower() not in {".dll", ".exe"} or path.name.lower() in VALVE_CLIENT_NAMES
                or not path.is_file()):
            continue
        data = path.read_bytes()
        steam_api = path.name.lower() in STEAM_API_NAMES
        if not steam_api and b"steam_api" not in data.lower():
            continue
        if steam_api:
            exported |= {"steam" + name.decode().lower() for name in FLAT_FAMILY.findall(data)}
        into = from_steam_api if steam_api else from_wrappers
        for version in named_versions(data, steam_api):
            into.setdefault(version, []).append(str(path.relative_to(folder)))
    found = dict(from_steam_api)
    for version, files in from_wrappers.items():
        if not exported or stem(version) in exported or version in found:
            found.setdefault(version, []).extend(files)
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--steamclient", type=Path, default=STEAMCLIENT,
                        help="built fumarole steamclient.dll whose served versions count")
    parser.add_argument("--json", action="store_true", help="print the gaps as JSON instead")
    options = parser.parse_args()

    served = set(version_strings(options.steamclient.read_bytes())) | RETIRED_BY_VALVE
    gaps = []
    for install in windows_installs():
        requested = requested_versions(Path(install["path"]))
        missing = {version: files for version, files in requested.items() if version not in served}
        if missing:
            gaps.append({"app_id": install["app_id"], "name": install["name"],
                         "missing": missing})
    if options.json:
        print(json.dumps(gaps, indent=1))
    else:
        for gap in gaps:
            listed = ", ".join(f"{version} ({files[0]})" for version, files in
                               sorted(gap["missing"].items()))
            print(f"{gap['app_id']}\t{gap['name']}\t{listed}")
        union = sorted({version for gap in gaps for version in gap["missing"]})
        print(f"{len(gaps)} games with gaps; missing: {', '.join(union) or 'none'}")
    return 1 if gaps else 0


if __name__ == "__main__":
    sys.exit(main())
