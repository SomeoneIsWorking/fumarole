"""Fresh-clone setup: provision pinned dependencies, then configure and build fumarole."""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

from tools.fumarole_tools import deps

ROOT = Path(__file__).resolve().parent


def main() -> int:
    prefixes = deps.provision(ROOT / "build" / "deps")
    build_dir = ROOT / "build" / "agent"
    subprocess.run(
        [
            "cmake", "-S", str(ROOT), "-B", str(build_dir), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            "-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++",
            "-DCMAKE_PREFIX_PATH=" + ";".join(str(p) for p in prefixes),
        ],
        check=True,
    )
    subprocess.run(["cmake", "--build", str(build_dir)], check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
