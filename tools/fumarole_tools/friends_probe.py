"""Shows the friends list a game sees: runs friends_probe.exe in an installed game's place.

Asks `fumarole launch <appid> --json` for the game's Wine command (prefix, staged steamclient,
environment), runs build/windows-x64's friends_probe.exe under fumarole-launch.exe instead of the
game, with the game's own steam_api64.dll, then closes the launch's cloud session as
`fumarole cloud --exited` does (no upload). Prints what the probe wrote: the friend count and one
line per friend. The probe's output and fumarole's log are kept in
scratch/wine/runs/<time>-friends/.
"""

from __future__ import annotations

import argparse
import os
import subprocess
from datetime import datetime
from pathlib import Path

from tools.fumarole_tools.wine_run import ROOT, SCRATCH, launch_command, sync_after_exit

PROBE = ROOT / "build" / "windows-x64" / "src" / "friends_probe.exe"


def windows_path(path: Path) -> str:
    return "Z:" + str(path).replace("/", "\\")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("app_id", type=int, help="installed Windows game to stand in for")
    parser.add_argument("steam_api", help="the game's steam_api64.dll, relative to its install")
    parser.add_argument(
        "--accessor", default="SteamAPI_SteamFriends_v017", help="the dll's ISteamFriends export"
    )
    parser.add_argument("--seconds", type=int, default=15, help="callbacks run before listing")
    options = parser.parse_args()

    run_dir = SCRATCH / "runs" / (datetime.now().strftime("%Y%m%d-%H%M%S") + "-friends")
    run_dir.mkdir(parents=True)
    launch = launch_command(options.app_id, run_dir, None, [], ["--no-cloud-upload"])
    install = Path(launch["executable"]).parent
    while not (install / options.steam_api).is_file() and install != install.parent:
        install = install.parent
    steam_api = install / options.steam_api
    output = run_dir / "friends.txt"
    launcher = next(i for i, part in enumerate(launch["command"]) if "fumarole-launch" in part)
    probe_args = [str(output), str(steam_api), options.accessor, str(options.seconds)]
    command = [
        *launch["command"][: launcher + 1],
        windows_path(PROBE),
        *(windows_path(Path(arg)) if arg.startswith("/") else arg for arg in probe_args),
    ]
    env = {**launch["env"], "FUMAROLE_GAME": windows_path(PROBE), "WINEDEBUG": "-all"}
    with (run_dir / "wine.log").open("w") as log:
        result = subprocess.run(
            command,
            env={**os.environ, **env},
            stdout=log,
            stderr=subprocess.STDOUT,
            cwd=launch["working_dir"],
            check=False,
            timeout=options.seconds + 180,
        )
    print(f"run {run_dir}: launcher exited {result.returncode}")
    # The prefix's registry is written when its wineserver exits; a killed server loses it.
    wineserver = Path(launch["command"][0]).parent / "wineserver"
    subprocess.run([str(wineserver), "-w"], env={**os.environ, **env}, check=False, timeout=120)
    sync_after_exit(options.app_id, run_dir, ["--no-cloud-upload"])
    print(output.read_text() if output.is_file() else "the probe wrote nothing")
    return 0 if output.is_file() else 1


if __name__ == "__main__":
    raise SystemExit(main())
