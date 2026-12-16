"""Run an installed Windows game with fumarole's steamclient, hidden in a headless Gamescope.

Asks `fumarole launch <appid> --json` for the Wine command (the app's prefix, staged binaries,
environment and launch option), runs it inside `gamescope --backend headless`, grabs one frame
from Gamescope's PipeWire stream after a delay, then stops the run by PID, syncs the app's cloud
as openSU does after a game exits (`fumarole cloud <appid> --exited`) and reports amdgpu kernel
faults seen meanwhile. With `--host` Gamescope runs plain `fumarole launch` instead, which waits for
Wine and syncs after the game ends. Valve's Steam client is not involved.

Usage: wine_run.py <appid> [--seconds S] [--wine WINE] [--unity-log] [--no-cloud-upload]
                   [--keep local|cloud] [--host] [--quit-keys ...] [--press-keys ...]
                   [--press-at S] [--dll-overrides O] [--args ...]
"""

from __future__ import annotations

import argparse
import json
import os
import signal
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRATCH = ROOT / "scratch" / "wine"
FUMAROLE = ROOT / "build" / "agent" / "src" / "fumarole"


def launch_command(app_id: int, run_dir: Path, wine: str | None, args: list[str],
                   cloud: list[str]) -> dict:
    log = run_dir / "fumarole.log"
    command = [str(FUMAROLE), "launch", str(app_id), "--json", "--log", str(log), *cloud]
    if wine:
        command += ["--wine", wine]
    command += ["--", *args]
    with (run_dir / "launch.log").open("w") as log:
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=log, text=True, check=False)
    if result.returncode != 0:
        raise SystemExit(f"fumarole launch failed; see {run_dir / 'launch.log'}")
    return json.loads(result.stdout)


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
        desktop = {os.environ.get("DISPLAY"), os.environ.get("WAYLAND_DISPLAY")} - {None, ""}
        for item in environ:
            if item.startswith(b"DISPLAY="):
                display = item.split(b"=", 1)[1].decode()
                if display and display not in desktop:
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


def sync_after_exit(app_id: int, run_dir: Path, cloud: list[str]) -> None:
    command = [str(FUMAROLE), "cloud", str(app_id), "--exited", "--json", *cloud]
    with (run_dir / "cloud.log").open("w") as log:
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=log, text=True, check=False)
    print(f"cloud sync after exit: status {result.returncode}, log {run_dir / 'cloud.log'}")
    if result.stdout:
        print(result.stdout.strip())


def amdgpu_faults(since: str) -> list[str]:
    log = subprocess.run(
        ["journalctl", "-k", "--since", since, "--no-pager", "-q"],
        capture_output=True, text=True, check=False,
    ).stdout
    return [line for line in log.splitlines() if "amdgpu" in line]


def cloud_flags(options: argparse.Namespace) -> list[str]:
    flags = [] if options.cloud_upload else ["--no-cloud-upload"]
    return flags + (["--keep", options.keep] if options.keep else [])


def host_prefix(gamescope_pid: int) -> Path | None:
    """WINEPREFIX of the Wine that `fumarole launch` started under this Gamescope."""
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            if os.getsid(int(entry.name)) != gamescope_pid:
                continue
            for item in (entry / "environ").read_bytes().split(b"\0"):
                if item.startswith(b"WINEPREFIX="):
                    return Path(item[len(b"WINEPREFIX="):].decode())
        except OSError:
            continue
    return None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("app_id", type=int)
    parser.add_argument("--seconds", type=float, default=40.0)
    parser.add_argument("--wine")
    # Unity's player log into the run directory.
    parser.add_argument("--unity-log", action="store_true")
    # Upload is the default, as in Steam; this turns it off for the run's syncs.
    parser.add_argument("--no-cloud-upload", dest="cloud_upload", action="store_false")
    parser.add_argument("--keep", choices=["local", "cloud"])
    # Run plain `fumarole launch` under Gamescope: the host waits for Wine and syncs after exit.
    parser.add_argument("--host", action="store_true")
    # Keys typed into the game after the frame (e.g. a menu path to Quit), then wait for its exit.
    parser.add_argument("--quit-keys", nargs="*", default=[])
    # Keys typed into the game at --press-at seconds, before the frame (e.g. to dismiss a boot
    # dialog so the frame shows what follows it).
    parser.add_argument("--press-keys", nargs="*", default=[])
    parser.add_argument("--press-at", type=float, default=0.0)
    # Added to fumarole's WINEDLLOVERRIDES, e.g. dinput8=b to run without a proxy-DLL mod loader.
    parser.add_argument("--dll-overrides")
    parser.add_argument("--args", nargs=argparse.REMAINDER, default=[])
    options = parser.parse_args()

    run_dir = SCRATCH / "runs" / datetime.now().strftime("%Y%m%d-%H%M%S")
    run_dir.mkdir(parents=True)
    tmp = SCRATCH / "tmp"
    tmp.mkdir(parents=True, exist_ok=True)
    game_args = list(options.args)
    if options.unity_log:
        game_args = ["-logFile", f"Z:{run_dir / 'game.log'}".replace("/", "\\"), *game_args]

    env = dict(os.environ)
    env.setdefault("WINEDEBUG", "-all")
    env["TMPDIR"] = str(tmp)
    # Gamescope 3.16 takes an empty WAYLAND_DISPLAY as a socket name and exits.
    env.pop("WAYLAND_DISPLAY", None)
    gamescope_command = ["gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "--",
                         "env", "WAYLAND_DISPLAY="]
    if options.host:
        command = [*gamescope_command, str(FUMAROLE), "launch", str(options.app_id), "--log",
                   str(run_dir / "fumarole.log"), *cloud_flags(options)]
        if options.wine:
            command += ["--wine", options.wine]
        command += ["--", *game_args]
        cwd = str(ROOT)
        prefix = None
    else:
        launch = launch_command(options.app_id, run_dir, options.wine, game_args,
                                cloud_flags(options))
        prefix = Path(launch["prefix"])
        env.update(launch["env"])
        if options.dll_overrides:
            env["WINEDLLOVERRIDES"] = f'{env["WINEDLLOVERRIDES"]};{options.dll_overrides}'
        command = [*gamescope_command, *launch["command"]]
        cwd = launch["working_dir"]
    since = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    with (run_dir / "wine.log").open("w") as output:
        gamescope = subprocess.Popen(command, env=env, stdout=output, stderr=subprocess.STDOUT,
                                     cwd=cwd, start_new_session=True)
    print(f"run {run_dir}, gamescope pid {gamescope.pid}", flush=True)
    try:
        deadline = time.monotonic() + options.seconds
        if options.press_keys:
            press_deadline = time.monotonic() + min(options.press_at, options.seconds)
            while time.monotonic() < press_deadline and gamescope.poll() is None:
                time.sleep(1)
            if gamescope.poll() is None:
                before = gamescope_node(gamescope.pid)
                if before is not None:
                    capture_frame(before, run_dir / "frame_before_press.png")
                    print(f"frame {run_dir / 'frame_before_press.png'} (before press)")
                send_keys(gamescope_display(gamescope.pid), options.press_keys)
        while time.monotonic() < deadline and gamescope.poll() is None:
            time.sleep(1)
        if options.host:
            prefix = host_prefix(gamescope.pid)
        node = gamescope_node(gamescope.pid)
        if gamescope.poll() is not None:
            print(f"gamescope exited early with {gamescope.returncode}")
        elif node is None:
            print("no gamescope PipeWire node")
        else:
            frame = run_dir / "frame.png"
            capture_frame(node, frame)
            print(f"frame {frame}")
        if options.quit_keys and gamescope.poll() is None and prefix is not None:
            send_keys(gamescope_display(gamescope.pid), options.quit_keys)
            quit_deadline = time.monotonic() + 30
            while launcher_running(prefix) and time.monotonic() < quit_deadline:
                time.sleep(1)
            print("game quit" if not launcher_running(prefix) else "game still running")
        if options.host and prefix is not None and gamescope.poll() is None:
            # The game ends; `fumarole launch` outlives it, syncs and exits, and Gamescope with it.
            subprocess.run(["wineserver", "-k"], env={**env, "WINEPREFIX": str(prefix)},
                           check=False)
            try:
                gamescope.wait(timeout=180)
                print(f"fumarole launch finished; gamescope exited with {gamescope.returncode}")
            except subprocess.TimeoutExpired:
                print("fumarole launch did not finish after the game ended")
    finally:
        if gamescope.poll() is None:
            os.killpg(gamescope.pid, signal.SIGTERM)
            try:
                gamescope.wait(timeout=15)
            except subprocess.TimeoutExpired:
                os.killpg(gamescope.pid, signal.SIGKILL)
                gamescope.wait()
        if prefix is not None:
            subprocess.run(["wineserver", "-k"], env={**env, "WINEPREFIX": str(prefix)},
                           check=False)
            for pid in prefix_processes(prefix):
                os.kill(pid, signal.SIGKILL)
    if not options.host:
        sync_after_exit(options.app_id, run_dir, cloud_flags(options))
    faults = amdgpu_faults(since)
    print(f"amdgpu kernel lines during the run: {len(faults)}")
    for line in faults:
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
