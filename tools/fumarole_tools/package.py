"""Builds fumarole for a package: one directory that runs without being installed.

On Linux the program carries its libraries, so it needs only the C library of its build image (glibc 2.39)
or newer. Beside it are the steamclients `bootstrap.py` built for Windows games and for this system's own,
and the licences of everything inside. Writes build/package/fumarole and
build/package/fumarole-<commit>-linux-x86_64.tar.xz with its .sha256, and prints that checksum, by which
openSU's packages pin it. Builds all of it first; refuses a tree with uncommitted changes.

On a Mac it is the program for Apple silicon, which needs only macOS 13.3 or newer, with the Windows files,
steamclient.dylib and the licences, signed ad hoc: build/package/fumarole-<commit>-macos-arm64.tar.xz.

With --android (on Linux) it is the program for Android on arm64, named libfumarole.so as an app may only execute
what is in its native library folder, with the Windows files and the licences:
build/package/fumarole-<commit>-android-arm64.tar.xz (docs/plans/android.md).

Usage: uv run --frozen python -m tools.fumarole_tools.package [--android] [--allow-dirty]
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

from bootstrap import build_all, configure_and_build
from tools.fumarole_tools import deps

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "package"
STAGED = ROOT / "build" / "agent" / "src"
# The Windows files `fumarole launch` stages (src/launch/wine_launch.cpp).
WINDOWS_FILES = ("fumarole-launch.exe", "fumarole-launch64.exe", "fumarole-make-program.exe",
                 "steamclient.dll", "steamclient64.dll")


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


def build_program(name: str, toolchain: deps.Toolchain, extra: list[str]) -> Path:
    """The program with its libraries inside, built for `toolchain` in build/<name>."""
    built = ROOT / "build" / name
    configure_and_build(
        built,
        toolchain,
        ["-DFUMAROLE_STANDALONE=ON", f"-DLUCENT_ROOT={deps.LUCENT_ROOT}", *extra],
        standalone=True,
    )
    return built / "src" / "fumarole"


def new_home() -> Path:
    """The package's directory, holding the Windows files so far."""
    home = OUT / "fumarole"
    if home.exists():
        shutil.rmtree(home)
    (home / "windows").mkdir(parents=True)
    for name in WINDOWS_FILES:
        shutil.copy2(STAGED / "windows" / name, home / "windows" / name)
    return home


def strip(*programs: Path) -> None:
    for program in programs:
        subprocess.run(["llvm-strip", "--strip-unneeded", str(program)], check=True)


def stage_linux() -> Path:
    linux = STAGED / "linux"
    program = build_program("standalone", deps.LINUX_X64, [])
    home = new_home()
    shutil.copy2(program, home / "fumarole")
    shutil.copytree(linux, home / "linux")
    strip(home / "fumarole", *sorted((home / "linux").rglob("*.so")))
    (home / "LICENSES.txt").write_text(licences())
    return home


def stage_android() -> Path:
    protoc = deps.prefix_of(deps.PROTOBUF, deps.HOST) / "bin" / "protoc"
    program = build_program("android-arm64", deps.ANDROID_ARM64, [f"-DFUMAROLE_PROTOC={protoc}"])
    home = new_home()
    shutil.copy2(program, home / "libfumarole.so")
    strip(home / "libfumarole.so")
    (home / "LICENSES.txt").write_text(licences())
    return home


def refuse_other_libraries(program: Path) -> None:
    """Ends the packaging when `program` links what a player's Mac lacks."""
    said = subprocess.run(["otool", "-L", str(program)], check=True, capture_output=True, text=True).stdout
    linked = [line.strip().split(" (")[0] for line in said.splitlines() if line.startswith("\t")]
    foreign = [name for name in linked if not name.startswith(("/usr/lib/", "/System/Library/", "@loader_path/"))]
    if foreign:
        raise SystemExit(f"{program.name} links what a player's Mac lacks: " + ", ".join(foreign))


def stage_macos() -> Path:
    protoc = deps.prefix_of(deps.PROTOBUF, deps.HOST) / "bin" / "protoc"
    # The libraries are universal for the steamclient; openSU's Mac app is for Apple silicon alone.
    program = build_program(
        "standalone", deps.MACOS_UNIVERSAL, [f"-DFUMAROLE_PROTOC={protoc}", "-DCMAKE_OSX_ARCHITECTURES=arm64"]
    )
    home = new_home()
    shutil.copy2(program, home / "fumarole")
    shutil.copytree(STAGED / "macos", home / "macos")
    refuse_other_libraries(home / "fumarole")
    for binary in (home / "fumarole", *sorted((home / "macos").rglob("*.dylib"))):
        subprocess.run(["strip", "-x", str(binary)], check=True)
        subprocess.run(["codesign", "--force", "--sign", "-", "--timestamp=none", str(binary)], check=True)
    (home / "LICENSES.txt").write_text(licences())
    return home


def refuse_machine_paths(home: Path) -> None:
    """Ends the packaging when a file in `home` names the home folder of whoever builds it (issue 37)."""
    folder = str(Path.home()).encode() + b"/"
    named = [
        f"{path.relative_to(home)}: {data[at:at + 160].split(bytes(1))[0].decode(errors='replace')}"
        for path in sorted(home.rglob("*"))
        if path.is_file() and (at := (data := path.read_bytes()).find(folder)) >= 0
    ]
    if named:
        raise SystemExit("these files name this machine's home folder:\n  " + "\n  ".join(named))


def archive(home: Path, version: str, system: str) -> Path:
    refuse_machine_paths(home)
    path = OUT / f"fumarole-{version}-{system}.tar.xz"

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
    parser.add_argument("--android", action="store_true", help="package the program for Android on arm64")
    parser.add_argument("--allow-dirty", action="store_true", help="package uncommitted changes, to try them")
    args = parser.parse_args()
    mac = sys.platform == "darwin"
    if not mac and not sys.platform.startswith("linux"):
        raise SystemExit("packages are built on Linux and on a Mac")
    if mac and args.android:
        raise SystemExit("the Android package is built on Linux")
    version = commit(args.allow_dirty)
    build_all()
    if args.android:
        archive(stage_android(), version, "android-arm64")
    elif mac:
        archive(stage_macos(), version, "macos-arm64")
    else:
        archive(stage_linux(), version, "linux-x86_64")
    return 0


if __name__ == "__main__":
    sys.exit(main())
