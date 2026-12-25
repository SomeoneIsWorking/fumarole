"""Fresh-clone setup: provision pinned dependencies, then configure and build fumarole.

Builds the host CLI into build/agent and the Windows steamclient (x86 and x64, with
fumarole-launch.exe) into build/windows-x86 and build/windows-x64, which copy their binaries into
build/agent/src/windows for `fumarole launch`. On macOS it also builds steamclient.dylib (universal
arm64 + x86_64) into build/macos-steamclient, copied into build/agent/src/macos. On Linux it builds
steamclient.so (x86_64 and i386, in the tools/containers/linux-steamclient podman image) into
build/linux-steamclient-x86_64 and build/linux-steamclient-i386, copied into
build/agent/src/linux/linux64 and linux32.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from tools.fumarole_tools import deps

ROOT = Path(__file__).resolve().parent


def configure_and_build(
    build_dir: Path, toolchain: deps.Toolchain, extra: list[str], standalone: bool = False
) -> None:
    prefixes = deps.provision(toolchain, ROOT / "build" / "deps", standalone)
    # CMake cannot move a configured tree to another toolchain.
    stamp = build_dir / ".fumarole-toolchain"
    moved = build_dir.is_dir() and (not stamp.is_file() or stamp.read_text() != toolchain.tag())
    toolchain.run(
        [
            "cmake", *(["--fresh"] if moved else []), "-S", str(ROOT), "-B", str(build_dir), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            *toolchain.cmake_args(),
            *deps.plain_path_args(),
            "-DCMAKE_PREFIX_PATH=" + ";".join(str(p) for p in prefixes),
            *extra,
        ]
    )
    stamp.write_text(toolchain.tag())
    toolchain.run(["cmake", "--build", str(build_dir)])


def build_all() -> None:
    """The host program and every file that goes beside it."""
    configure_and_build(ROOT / "build" / "agent", deps.HOST, [])
    protoc = deps.prefix_of(deps.PROTOBUF, deps.HOST) / "bin" / "protoc"
    # Beside the host executable, where `fumarole launch` looks for them.
    stage = ROOT / "build" / "agent" / "src" / "windows"
    for name, toolchain in (("windows-x86", deps.WINDOWS_X86), ("windows-x64", deps.WINDOWS_X64)):
        configure_and_build(
            ROOT / "build" / name,
            toolchain,
            [f"-DFUMAROLE_PROTOC={protoc}", f"-DFUMAROLE_WINDOWS_STAGE_DIR={stage}"],
        )
    if sys.platform.startswith("linux"):
        # steamclient.so for games' own Linux builds, 64- and 32-bit, beside the host executable.
        for arch, toolchain in (("x86_64", deps.LINUX_X64), ("i386", deps.LINUX_I386)):
            configure_and_build(
                ROOT / "build" / f"linux-steamclient-{arch}",
                toolchain,
                [
                    "-DFUMAROLE_LINUX_STEAMCLIENT=ON",
                    f"-DLUCENT_ROOT={deps.LUCENT_ROOT}",
                    f"-DFUMAROLE_LINUX_STAGE_DIR={ROOT / 'build' / 'agent' / 'src' / 'linux'}",
                ],
            )
    if sys.platform == "darwin":
        # steamclient.dylib for games' own macOS builds, beside the host executable too.
        configure_and_build(
            ROOT / "build" / "macos-steamclient",
            deps.MACOS_UNIVERSAL,
            [
                "-DFUMAROLE_MACOS_STEAMCLIENT=ON",
                f"-DFUMAROLE_PROTOC={protoc}",
                f"-DFUMAROLE_MACOS_STAGE_DIR={ROOT / 'build' / 'agent' / 'src' / 'macos'}",
            ],
        )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        prog="run.sh",
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.parse_args(argv)
    build_all()
    return 0


if __name__ == "__main__":
    sys.exit(main())
