"""Builds fumarole for a package: one directory that runs without being installed.

The program carries its libraries, so it needs only the C library of its build image (glibc 2.39) or
newer. Beside it are the steamclients `bootstrap.py` built for Windows games and for this system's own,
and the licences of everything inside. Writes build/package/fumarole and
build/package/fumarole-<commit>-linux-x86_64.tar.xz with its .sha256, and prints that checksum, by which
openSU's packages pin it. Run bootstrap.py first; refuses a tree with uncommitted changes.

Usage: uv run --frozen python -m tools.fumarole_tools.package [--allow-dirty]
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

from bootstrap import configure_and_build
from tools.fumarole_tools import deps

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "package"
STAGED = ROOT / "build" / "agent" / "src"
BUILT = ROOT / "build" / "standalone"
NAME = "linux-x86_64"


def commit(allow_dirty: bool) -> str:
    def git(*args: str) -> str:
        said = subprocess.run(["git", "-C", str(ROOT), *args], check=True, capture_output=True, text=True)
        return said.stdout.strip()

    if git("status", "--porcelain", "--untracked-files=no") and not allow_dirty:
        raise SystemExit("the tree has uncommitted changes; a package is pinned by its commit")
    return git("rev-parse", "--short=12", "HEAD")


def licences() -> str:
    parts = [f"fumarole\n\n{(ROOT / 'LICENSE').read_text().strip()}"]
    parts.append(f"Lucent\n\n{(deps.LUCENT_ROOT / 'LICENSE').read_text().strip()}")
    for dep in deps.STANDALONE_DEPS:
        parts.append(f"{dep.name} {dep.version}\n\n{deps.licences(dep, ROOT / 'build' / 'deps')}")
    parts.append(f"llvm-mingw {deps.LLVM_MINGW_VERSION}\n\n{deps.llvm_mingw_licences()}")
    return ("\n\n" + "=" * 80 + "\n\n").join(parts) + "\n"


def stage() -> Path:
    windows, linux = STAGED / "windows", STAGED / "linux"
    if not windows.is_dir() or not (linux / "linux64" / "steamclient.so").is_file():
        raise SystemExit(f"no steamclients in {STAGED}; run bootstrap.py first")
    configure_and_build(
        BUILT,
        deps.LINUX_X64,
        ["-DFUMAROLE_STANDALONE=ON", f"-DLUCENT_ROOT={deps.LUCENT_ROOT}"],
        standalone=True,
    )
    home = OUT / "fumarole"
    if home.exists():
        shutil.rmtree(home)
    home.mkdir(parents=True)
    shutil.copy2(BUILT / "src" / "fumarole", home / "fumarole")
    shutil.copytree(windows, home / "windows")
    shutil.copytree(linux, home / "linux")
    for program in (home / "fumarole", *sorted((home / "linux").rglob("*.so"))):
        subprocess.run(["llvm-strip", "--strip-unneeded", str(program)], check=True)
    (home / "LICENSES.txt").write_text(licences())
    return home


def archive(home: Path, version: str) -> Path:
    path = OUT / f"fumarole-{version}-{NAME}.tar.xz"

    def plain(entry: tarfile.TarInfo) -> tarfile.TarInfo:
        entry.uid = entry.gid = 0
        entry.uname = entry.gname = ""
        entry.mtime = 0
        return entry

    with tarfile.open(path, "w:xz") as tar:
        tar.add(home, arcname="fumarole", filter=plain)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    path.with_name(path.name + ".sha256").write_text(f"{digest}  {path.name}\n")
    print(f"{digest}  {path} ({path.stat().st_size / 1e6:.1f} MB)")
    return path


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("--allow-dirty", action="store_true", help="package uncommitted changes, to try them")
    args = parser.parse_args()
    if not sys.platform.startswith("linux"):
        raise SystemExit("packages are built on Linux only so far")
    version = commit(args.allow_dirty)
    archive(stage(), version)
    return 0


if __name__ == "__main__":
    sys.exit(main())
