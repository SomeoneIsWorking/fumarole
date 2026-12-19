"""Install the built fumarole for this user, so other programs (openSU) find it on PATH.

Copies build/agent/src/fumarole, the Windows steamclient beside it (`windows/`) and this OS's own
(`macos/` on macOS, `linux/` on Linux) into `<prefix>/libexec/fumarole`, then links
`<prefix>/bin/fumarole` to it; `fumarole launch` finds them beside its resolved executable. Run
after a build; a running fumarole keeps its copy.

Usage: install.py [--prefix DIR]   (default ~/.local)
"""

from __future__ import annotations

import argparse
import os
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILT = ROOT / "build" / "agent" / "src"


def install(prefix: Path) -> Path:
    program = BUILT / "fumarole"
    windows = BUILT / "windows"
    if not program.is_file() or not windows.is_dir():
        raise SystemExit(f"no built fumarole with its windows/ in {BUILT}; build it first")
    home = prefix / "libexec" / "fumarole"
    staged = prefix / "libexec" / "fumarole.new"
    if staged.exists():
        shutil.rmtree(staged)
    staged.mkdir(parents=True)
    shutil.copy2(program, staged / "fumarole")
    shutil.copytree(windows, staged / "windows")
    if sys.platform == "darwin":
        native, built = "macos", Path("macos") / "steamclient.dylib"
    else:
        native, built = "linux", Path("linux") / "linux64" / "steamclient.so"
    if not (BUILT / built).is_file():
        raise SystemExit(f"no {built} in {BUILT}; run bootstrap.py first")
    shutil.copytree(BUILT / native, staged / native)
    old = prefix / "libexec" / "fumarole.old"
    if old.exists():
        shutil.rmtree(old)
    if home.exists():
        home.rename(old)
    staged.rename(home)
    if old.exists():
        shutil.rmtree(old)
    link = prefix / "bin" / "fumarole"
    link.parent.mkdir(parents=True, exist_ok=True)
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to(home / "fumarole")
    return link


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--prefix", type=Path, default=Path(os.path.expanduser("~/.local")))
    args = parser.parse_args()
    link = install(args.prefix)
    print(f"installed {link} -> {link.resolve()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
