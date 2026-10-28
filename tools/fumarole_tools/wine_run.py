"""Run a Windows game under Wine with fumarole's steamclient, hidden in a headless Gamescope.

Stages fumarole-launch.exe, steamclient.dll and steamclient64.dll from the Windows build trees,
starts `fumarole-launch <game>` in a scratch Wine prefix inside `gamescope --backend headless`,
grabs one frame from Gamescope's PipeWire stream after a delay, then stops the run by PID and
reports amdgpu kernel faults seen meanwhile. Valve's Steam client is not involved: the prefix's
only ActiveProcess entry is the one fumarole-launch writes.

Usage: wine_run.py <game.exe> --app-id N [--seconds S] [--wine WINE] [--args ...]
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import signal
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRATCH = ROOT / "scratch" / "wine"
BUILDS = {
    "fumarole-launch.exe": ROOT / "build" / "windows-x86" / "src" / "fumarole-launch.exe",
    "steamclient.dll": ROOT / "build" / "windows-x86" / "src" / "steamclient.dll",
    "steamclient64.dll": ROOT / "build" / "windows-x64" / "src" / "steamclient64.dll",
}


def windows_path(path: Path) -> str:
    # Wine maps the host root to drive Z:.
    return "Z:" + str(path.resolve()).replace("/", "\\")


def stage(into: Path) -> Path:
    into.mkdir(parents=True, exist_ok=True)
    for name, built in BUILDS.items():
        if not built.exists():
            raise SystemExit(f"{built} is missing; build the Windows trees first")
        shutil.copy2(built, into / name)
    return into / "fumarole-launch.exe"


def gamescope_node(pid: int) -> str | None:
    """Serial of the PipeWire video node of the Gamescope with this PID (others may run)."""
    listing = subprocess.run(["pw-dump"], capture_output=True, text=True, check=True)
    dump = json.loads(listing.stdout)
    clients = {
        entry["id"]
        for entry in dump
        if entry.get("type") == "PipeWire:Interface:Client"
        and str(entry.get("info", {}).get("props", {}).get("application.process.id")) == str(pid)
    }
    for entry in dump:
        props = entry.get("info", {}).get("props", {})
        if (entry.get("type") == "PipeWire:Interface:Node"
                and props.get("node.name") == "gamescope"
                and props.get("client.id") in clients):
            return props["object.serial"]
    return None


def capture_frame(node: str, out: Path) -> None:
    subprocess.run(
        [
            "gst-launch-1.0", "-q", "pipewiresrc", f"target-object={node}", "num-buffers=1",
            "!", "videoconvert", "!", "pngenc", "!", "filesink", f"location={out}",
        ],
        check=True,
        timeout=30,
    )


def host_config_dir() -> Path:
    # The CLI's Config rule; the game's steamclient gets it as FUMAROLE_CONFIG_DIR.
    base = os.environ.get("XDG_CONFIG_HOME") or str(Path.home() / ".config")
    return Path(base) / "fumarole"


def prefix_processes(prefix: Path) -> list[int]:
    """PIDs of this user's processes running in the Wine prefix."""
    pids = []
    marker = f"WINEPREFIX={prefix}".encode()
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            environ = (entry / "environ").read_bytes()
        except OSError:
            continue
        if marker in environ.split(b"\0"):
            pids.append(int(entry.name))
    return pids


def gamescope_display(gamescope_pid: int) -> str:
    """The X display Gamescope gave its child (its reaper), never the desktop's."""
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            stat = (entry / "stat").read_text()
            environ = (entry / "environ").read_bytes().split(b"\0")
        except OSError:
            continue
        parent = int(stat.rsplit(")", 1)[1].split()[1])
        if parent != gamescope_pid:
            continue
        for item in environ:
            if item.startswith(b"DISPLAY="):
                display = item.split(b"=", 1)[1].decode()
                if display and display != os.environ.get("DISPLAY"):
                    return display
    raise SystemExit("no Gamescope display found; refusing to type into the desktop")


def launcher_running(prefix: Path) -> bool:
    for pid in prefix_processes(prefix):
        try:
            if Path(f"/proc/{pid}/comm").read_text().strip() == "fumarole-launch":
                return True
        except OSError:
            continue
    return False


def send_keys(display: str, keys: list[str]) -> None:
    for key in keys:
        subprocess.run(["xdotool", "key", key], env={**os.environ, "DISPLAY": display}, check=True)
        time.sleep(0.5)


def amdgpu_faults(since: str) -> list[str]:
    log = subprocess.run(
        ["journalctl", "-k", "--since", since, "--no-pager", "-q"],
        capture_output=True, text=True, check=False,
    ).stdout
    return [line for line in log.splitlines() if "amdgpu" in line]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("game", type=Path)
    parser.add_argument("--app-id", type=int, required=True)
    parser.add_argument("--seconds", type=float, default=40.0)
    parser.add_argument("--wine", default="wine")
    # Keys typed into the game after the frame (e.g. a menu path to Quit), then wait for its exit.
    parser.add_argument("--quit-keys", nargs="*", default=[])
    parser.add_argument("--args", nargs=argparse.REMAINDER, default=[])
    options = parser.parse_args()

    run_dir = SCRATCH / "runs" / datetime.now().strftime("%Y%m%d-%H%M%S")
    run_dir.mkdir(parents=True)
    tmp = SCRATCH / "tmp"
    tmp.mkdir(parents=True, exist_ok=True)
    launcher = stage(SCRATCH / "steamclient")

    prefix = SCRATCH / "prefix"
    env = dict(os.environ)
    env.setdefault("WINEDEBUG", "-all")
    env.update({
        "WINEPREFIX": str(prefix),
        "FUMAROLE_CONFIG_DIR": str(host_config_dir()),
        "TMPDIR": str(tmp),
        # No Mono or Gecko install prompts in a fresh prefix.
        "WINEDLLOVERRIDES": "mscoree,mshtml=",
        "SteamAppId": str(options.app_id),
        "LUCENT_LOG_FILE": windows_path(run_dir / "fumarole.log"),
        "WAYLAND_DISPLAY": "",
    })
    game_args = ["-logFile", windows_path(run_dir / "game.log"), *options.args]
    command = [
        "gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "--",
        "env", "WAYLAND_DISPLAY=", options.wine, windows_path(launcher),
        windows_path(options.game), *game_args,
    ]
    since = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    with (run_dir / "wine.log").open("w") as output:
        gamescope = subprocess.Popen(command, env=env, stdout=output, stderr=subprocess.STDOUT,
                                     cwd=options.game.parent, start_new_session=True)
    print(f"run {run_dir}, gamescope pid {gamescope.pid}", flush=True)
    try:
        deadline = time.monotonic() + options.seconds
        while time.monotonic() < deadline and gamescope.poll() is None:
            time.sleep(1)
        node = gamescope_node(gamescope.pid)
        if gamescope.poll() is not None:
            print(f"gamescope exited early with {gamescope.returncode}")
        elif node is None:
            print("no gamescope PipeWire node")
        else:
            frame = run_dir / "frame.png"
            capture_frame(node, frame)
            print(f"frame {frame}")
        if options.quit_keys and gamescope.poll() is None:
            send_keys(gamescope_display(gamescope.pid), options.quit_keys)
            quit_deadline = time.monotonic() + 30
            while launcher_running(prefix) and time.monotonic() < quit_deadline:
                time.sleep(1)
            print("game quit" if not launcher_running(prefix) else "game still running")
    finally:
        if gamescope.poll() is None:
            os.killpg(gamescope.pid, signal.SIGTERM)
            try:
                gamescope.wait(timeout=15)
            except subprocess.TimeoutExpired:
                os.killpg(gamescope.pid, signal.SIGKILL)
                gamescope.wait()
        subprocess.run(["wineserver", "-k"], env=env, check=False)
        for pid in prefix_processes(prefix):
            os.kill(pid, signal.SIGKILL)
    faults = amdgpu_faults(since)
    print(f"amdgpu kernel lines during the run: {len(faults)}")
    for line in faults:
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
