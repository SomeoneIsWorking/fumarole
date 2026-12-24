"""Run an installed game with fumarole's steamclient, hidden in a headless Gamescope.

Asks `fumarole launch <appid> --json` for the command (Wine for a Windows build; for this OS's own
build `fumarole steam-host`, stopped with SIGTERM), (the app's prefix, staged binaries,
environment, launch option and the command that stops this launch), runs it inside
`gamescope --backend headless`, grabs one frame from Gamescope's PipeWire stream after a delay, then
stops its own game through the launcher's `--stop` and its own Gamescope by PID, syncs the app's
cloud as openSU does after a game exits (`fumarole cloud <appid> --exited`) and reports amdgpu
kernel faults seen meanwhile. Other games in the shared prefix keep running. With `--host` Gamescope
runs plain `fumarole launch` instead, which waits for Wine and syncs after the game ends; the run
ends it with SIGTERM. Valve's Steam client is not involved.

Usage: wine_run.py <appid> [--alongside APPID ...] [--stagger S] [--stop-first-at S] [--seconds S] [--wine WINE] [--desktop SPEC] [--size WxH] [--unity-log] [--no-cloud-upload]
                   [--keep local|cloud] [--host] [--quit-keys ...] [--keys STEP ...]
                   [--dll-overrides O] [--args ...]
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


def headless_gamescope(size: str) -> list[str]:
    width, height = size.split("x")
    return ["gamescope", "--backend", "headless", "-W", width, "-H", height, "--"]


def launch_command(app_id: int, run_dir: Path, args: list[str], flags: list[str]) -> dict:
    log = run_dir / "fumarole.log"
    command = [str(FUMAROLE), "launch", str(app_id), "--json", "--log", str(log), *flags]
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


def descendants(root: int) -> set[int]:
    """PIDs of the processes below `root` (its own run, never another's)."""
    children: dict[int, list[int]] = {}
    for entry in Path("/proc").iterdir():
        if not entry.name.isdigit():
            continue
        try:
            parent = int((entry / "stat").read_text().rsplit(")", 1)[1].split()[1])
        except OSError:
            continue
        children.setdefault(parent, []).append(int(entry.name))
    found: set[int] = set()
    pending = [root]
    while pending:
        for child in children.get(pending.pop(), []):
            if child not in found:
                found.add(child)
                pending.append(child)
    return found


def own_process(gamescope_pid: int, comm: str) -> int | None:
    """The process named `comm` that this run's Gamescope started."""
    for pid in descendants(gamescope_pid):
        try:
            if Path(f"/proc/{pid}/comm").read_text().strip() == comm:
                return pid
        except OSError:
            continue
    return None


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


# How long a key is held: a game polling input once per frame sees a press this long.
KEY_HOLD = 0.1


def press_key(display: str, key: str) -> None:
    env = {**os.environ, "DISPLAY": display}
    subprocess.run(["xdotool", "keydown", key], env=env, check=True)
    time.sleep(KEY_HOLD)
    subprocess.run(["xdotool", "keyup", key], env=env, check=True)


def send_keys(display: str, keys: list[str]) -> None:
    for key in keys:
        press_key(display, key)
        time.sleep(0.5)


def is_wait(step: str) -> bool:
    try:
        float(step)
    except ValueError:
        return False
    return True


def run_key_steps(steps: list[str], gamescope: subprocess.Popen, run_dir: Path) -> None:
    """Walks `--keys`: a number waits that many seconds, `frame` saves frame_key_<n>.png, any other
    word is an xdotool key name pressed into the game on this run's Gamescope display."""
    frames = 0
    for step in steps:
        if gamescope.poll() is not None:
            print(f"gamescope exited before key step {step!r}")
            return
        if is_wait(step):
            time.sleep(float(step))
        elif step == "frame":
            frames += 1
            frame_now(gamescope.pid, run_dir / f"frame_key_{frames}.png")
        else:
            press_key(gamescope_display(gamescope.pid), step)
            print(f"key {step}", flush=True)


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


def launch_flags(options: argparse.Namespace) -> list[str]:
    flags = cloud_flags(options)
    if options.wine:
        flags += ["--wine", options.wine]
    if options.desktop:
        flags += ["--desktop", options.desktop]
    return flags


def stop_own_game(launch: dict, env: dict, gamescope_pid: int) -> None:
    """Ends this run's game only: through its launcher's `--stop` (fumarole-launch.exe), or for a
    native build, which has no stop command, with SIGTERM to its `fumarole steam-host`."""
    if not launch["stop_command"]:
        host = own_process(gamescope_pid, "fumarole")
        if host is not None:
            os.kill(host, signal.SIGTERM)
            deadline = time.monotonic() + 15
            while own_process(gamescope_pid, "fumarole") == host and time.monotonic() < deadline:
                time.sleep(0.5)
        print(f"stop: SIGTERM to steam-host {host}")
        return
    result = subprocess.run(launch["stop_command"], env={**env, **launch["env"]},
                            capture_output=True, text=True, check=False, timeout=60)
    said = [line for line in result.stderr.splitlines() if "fumarole-launch" in line]
    print(f"stop: launcher --stop exited {result.returncode} {' '.join(said)}".rstrip())


def frame_now(gamescope_pid: int, out: Path) -> None:
    node = gamescope_node(gamescope_pid)
    if node is None:
        print(f"no gamescope PipeWire node for {out.name}")
        return
    try:
        capture_frame(node, out)
    except subprocess.CalledProcessError as failure:
        print(f"no frame {out.name}: gst-launch exited {failure.returncode}")
        return
    except subprocess.TimeoutExpired:
        # Gamescope sends a frame only when its picture changes.
        out.unlink(missing_ok=True)
        print(f"no frame {out.name}: the picture did not change for 30 s")
        return
    print(f"frame {out}")


def run_together(options: argparse.Namespace, run_dir: Path, env: dict, game_args: list[str]) -> None:
    """Several games side by side in the shared prefix, on one Gamescope display.

    One Wine session spans one X display, so the games share this run's Gamescope, whose primary
    child holds the prefix's session (`fumarole-launch.exe --hold-prefix`) as openSU's prefix
    owner does. The first game is stopped through its own `--stop` at --stop-first-at; the others
    must keep running to the end.
    """
    app_ids = [options.app_id, *options.alongside]
    launches = [launch_command(app_id, run_dir, game_args, launch_flags(options))
                for app_id in app_ids]
    first = launches[0]
    holder = [*first["stop_command"][:2], "--hold-prefix"]
    shared_env = {**env, **first["env"]}
    command = [*headless_gamescope(options.size), "env", "WAYLAND_DISPLAY=", *holder]
    with (run_dir / "holder.log").open("w") as output:
        gamescope = subprocess.Popen(command, env=shared_env, stdout=output,
                                     stderr=subprocess.STDOUT, start_new_session=True)
    print(f"run {run_dir}, gamescope pid {gamescope.pid} holding the prefix", flush=True)
    games: list[subprocess.Popen] = []
    try:
        time.sleep(options.stagger)
        display = gamescope_display(gamescope.pid)
        for index, launch in enumerate(launches):
            game_env = {**env, **launch["env"], "DISPLAY": display}
            if options.dll_overrides:
                game_env["WINEDLLOVERRIDES"] = f'{game_env["WINEDLLOVERRIDES"]};{options.dll_overrides}'
            with (run_dir / f"wine-{app_ids[index]}.log").open("w") as output:
                games.append(subprocess.Popen(launch["command"], env=game_env, stdout=output,
                                              stderr=subprocess.STDOUT, cwd=launch["working_dir"],
                                              start_new_session=True))
            print(f"app {app_ids[index]} started as pid {games[-1].pid}", flush=True)
            time.sleep(options.stagger)
            frame_now(gamescope.pid, run_dir / f"frame_{index + 1}_{app_ids[index]}.png")
        started = time.monotonic()
        while time.monotonic() < started + options.stop_first_at:
            time.sleep(1)
        print(f"running before the stop: {[g.poll() is None for g in games]}")
        stop_own_game(first, env, gamescope.pid)
        try:
            games[0].wait(timeout=30)
        except subprocess.TimeoutExpired:
            pass
        print(f"app {app_ids[0]} launcher exited with {games[0].poll()}")
        while time.monotonic() < started + options.seconds:
            time.sleep(1)
        alive = {app_id: game.poll() is None for app_id, game in zip(app_ids, games)}
        print(f"running at the end: {alive}")
        frame_now(gamescope.pid, run_dir / "frame.png")
    finally:
        for launch, game in zip(launches, games):
            if game.poll() is None:
                stop_own_game(launch, env)
        os.killpg(gamescope.pid, signal.SIGTERM)
        try:
            gamescope.wait(timeout=15)
        except subprocess.TimeoutExpired:
            os.killpg(gamescope.pid, signal.SIGKILL)
            gamescope.wait()
    for app_id in app_ids:
        sync_after_exit(app_id, run_dir, cloud_flags(options))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("app_id", type=int)
    parser.add_argument("--seconds", type=float, default=40.0)
    parser.add_argument("--wine")
    parser.add_argument("--desktop", metavar="SPEC",
                        help="run the game in a Wine virtual desktop, e.g. shell,1280x720")
    parser.add_argument("--size", default="1280x720", metavar="WxH", help="the hidden screen")
    # Unity's player log into the run directory.
    parser.add_argument("--unity-log", action="store_true")
    # Upload is the default, as in Steam; this turns it off for the run's syncs.
    parser.add_argument("--no-cloud-upload", dest="cloud_upload", action="store_false")
    parser.add_argument("--keep", choices=["local", "cloud"])
    # Run plain `fumarole launch` under Gamescope: the host waits for Wine and syncs after exit.
    parser.add_argument("--host", action="store_true")
    # Keys typed into the game after the frame (e.g. a menu path to Quit), then wait for its exit.
    parser.add_argument("--quit-keys", nargs="*", default=[])
    parser.add_argument(
        "--keys", nargs="+", default=[], metavar="STEP",
        help="steps walked in order from the game's start, before the final frame: a number "
             "waits that many seconds, 'frame' saves frame_key_<n>.png, any other word is an "
             "xdotool key name pressed (held 0.1 s) into the game, e.g. "
             "--keys 80 Return 3 Down 1 Down 1 Return 3 frame")
    # Added to fumarole's WINEDLLOVERRIDES, e.g. dinput8=b to run without a proxy-DLL mod loader.
    parser.add_argument("--dll-overrides")
    # Games run beside app_id in the same prefix and Gamescope; app_id is stopped at
    # --stop-first-at seconds after the last one started, and the run ends at --seconds after it.
    parser.add_argument("--alongside", nargs="+", type=int, default=[])
    parser.add_argument("--stagger", type=float, default=20.0)
    parser.add_argument("--stop-first-at", type=float, default=20.0)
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
    gamescope_command = [*headless_gamescope(options.size), "env", "WAYLAND_DISPLAY="]
    if options.alongside:
        since = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        run_together(options, run_dir, env, game_args)
        print(f"amdgpu kernel lines during the run: {len(amdgpu_faults(since))}")
        return 0
    if options.host:
        command = [*gamescope_command, str(FUMAROLE), "launch", str(options.app_id), "--log",
                   str(run_dir / "fumarole.log"), *launch_flags(options)]
        command += ["--", *game_args]
        cwd = str(ROOT)
        launch = None
    else:
        launch = launch_command(options.app_id, run_dir, game_args, launch_flags(options))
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
        run_key_steps(options.keys, gamescope, run_dir)
        while time.monotonic() < deadline and gamescope.poll() is None:
            time.sleep(1)
        if gamescope.poll() is not None:
            print(f"gamescope exited early with {gamescope.returncode}")
        else:
            frame_now(gamescope.pid, run_dir / "frame.png")
        if options.quit_keys and gamescope.poll() is None:
            send_keys(gamescope_display(gamescope.pid), options.quit_keys)
            quit_deadline = time.monotonic() + 30
            while (own_process(gamescope.pid, "fumarole-launch") is not None
                   and time.monotonic() < quit_deadline):
                time.sleep(1)
            quit_ok = own_process(gamescope.pid, "fumarole-launch") is None
            print("game quit" if quit_ok else "game still running")
        host = own_process(gamescope.pid, "fumarole") if options.host else None
        if host is not None and gamescope.poll() is None:
            # `fumarole launch` stops its own game, syncs and exits, and Gamescope with it.
            os.kill(host, signal.SIGTERM)
            try:
                gamescope.wait(timeout=180)
                print(f"fumarole launch finished; gamescope exited with {gamescope.returncode}")
            except subprocess.TimeoutExpired:
                print("fumarole launch did not finish after the game ended")
    finally:
        if launch is not None and gamescope.poll() is None:
            stop_own_game(launch, env, gamescope.pid)
        if gamescope.poll() is None:
            os.killpg(gamescope.pid, signal.SIGTERM)
            try:
                gamescope.wait(timeout=15)
            except subprocess.TimeoutExpired:
                os.killpg(gamescope.pid, signal.SIGKILL)
                gamescope.wait()
    if not options.host:
        sync_after_exit(options.app_id, run_dir, cloud_flags(options))
    faults = amdgpu_faults(since)
    print(f"amdgpu kernel lines during the run: {len(faults)}")
    for line in faults:
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
