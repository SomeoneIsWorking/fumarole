"""Pinned third-party C++ releases, built once per toolchain into a shared prefix."""

from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import tarfile
import urllib.request
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Dependency:
    name: str
    version: str
    url: str
    sha256: str
    cmake_args: tuple[str, ...]
    # Directory of the top-level CMakeLists.txt inside the release tarball.
    source_subdir: str = "."


ABSEIL = Dependency(
    name="abseil-cpp",
    version="20260107.1",
    url="https://github.com/abseil/abseil-cpp/releases/download/20260107.1/abseil-cpp-20260107.1.tar.gz",
    sha256="4314e2a7cbac89cac25a2f2322870f343d81579756ceff7f431803c2c9090195",
    cmake_args=("-DABSL_BUILD_TESTING=OFF", "-DABSL_PROPAGATE_CXX_STD=ON"),
)

PROTOBUF = Dependency(
    name="protobuf",
    version="36.2",
    url="https://github.com/protocolbuffers/protobuf/releases/download/v36.2/protobuf-36.2.tar.gz",
    sha256="3d9642a662d10e68ebae5e53f14dcce5105684212d5078f8e0d47d1ab3ae6b64",
    cmake_args=(
        "-Dprotobuf_BUILD_TESTS=OFF",
        "-Dprotobuf_BUILD_CONFORMANCE=OFF",
        "-Dprotobuf_BUILD_EXAMPLES=OFF",
        "-Dprotobuf_BUILD_LIBUPB=OFF",
        "-Dprotobuf_BUILD_SHARED_LIBS=OFF",
        "-Dprotobuf_ABSL_PROVIDER=package",
        "-Dprotobuf_WITH_ZLIB=OFF",
    ),
)

XZ = Dependency(
    name="xz",
    version="5.8.4",
    url="https://github.com/tukaani-project/xz/releases/download/v5.8.4/xz-5.8.4.tar.gz",
    sha256="0014c7886930454fe8bd4228665b51af55eeae560ea135c9c4cd33f55b2591d9",
    cmake_args=(
        "-DBUILD_TESTING=OFF",
        "-DXZ_NLS=OFF",
        "-DXZ_DOC=OFF",
        "-DXZ_TOOL_XZ=OFF",
        "-DXZ_TOOL_XZDEC=OFF",
        "-DXZ_TOOL_LZMADEC=OFF",
        "-DXZ_TOOL_LZMAINFO=OFF",
        "-DXZ_TOOL_SCRIPTS=OFF",
        "-DXZ_TOOL_SYMLINKS=OFF",
        "-DXZ_TOOL_SYMLINKS_LZMA=OFF",
    ),
)

ZSTD = Dependency(
    name="zstd",
    version="1.5.7",
    url="https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz",
    sha256="eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3",
    cmake_args=(
        "-DZSTD_BUILD_PROGRAMS=OFF",
        "-DZSTD_BUILD_SHARED=OFF",
        "-DZSTD_BUILD_STATIC=ON",
        "-DZSTD_BUILD_TESTS=OFF",
        "-DZSTD_LEGACY_SUPPORT=OFF",
    ),
    source_subdir="build/cmake",
)

ALL = (ABSEIL, PROTOBUF, XZ, ZSTD)


def toolchain_tag() -> str:
    out = subprocess.run(["clang++", "--version"], check=True, capture_output=True, text=True)
    major = out.stdout.split("version", 1)[1].split()[0].split(".")[0]
    return f"clang{major}"


def prefix_root() -> Path:
    base = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(base) / "fumarole-deps" / toolchain_tag()


def prefix_of(dep: Dependency) -> Path:
    return prefix_root() / f"{dep.name}-{dep.version}"


def _download(dep: Dependency, into: Path) -> Path:
    into.mkdir(parents=True, exist_ok=True)
    archive = into / Path(dep.url).name
    if not archive.exists():
        tmp = archive.with_suffix(".part")
        with urllib.request.urlopen(dep.url) as response, tmp.open("wb") as out:
            shutil.copyfileobj(response, out)
        tmp.rename(archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != dep.sha256:
        archive.unlink()
        raise RuntimeError(f"{dep.name} {dep.version}: sha256 {digest} != pinned {dep.sha256}")
    return archive


def _extract(archive: Path, into: Path) -> Path:
    if into.exists():
        shutil.rmtree(into)
    into.mkdir(parents=True)
    with tarfile.open(archive) as tar:
        tar.extractall(into, filter="data")
    (top,) = list(into.iterdir())
    return top


def build(dep: Dependency, work: Path) -> Path:
    prefix = prefix_of(dep)
    stamp = prefix / ".fumarole-built"
    if stamp.exists():
        return prefix
    archive = _download(dep, work / "downloads")
    source = _extract(archive, work / "src" / dep.name)
    build_dir = work / "build" / dep.name
    if build_dir.exists():
        shutil.rmtree(build_dir)
    prefix_path = ";".join(str(prefix_of(d)) for d in ALL if d != dep)
    subprocess.run(
        [
            "cmake", "-S", str(source / dep.source_subdir), "-B", str(build_dir), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            "-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++",
            "-DCMAKE_CXX_STANDARD=20",
            "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
            "-DCMAKE_CXX_VISIBILITY_PRESET=hidden",
            "-DCMAKE_VISIBILITY_INLINES_HIDDEN=ON",
            "-DBUILD_SHARED_LIBS=OFF",
            f"-DCMAKE_PREFIX_PATH={prefix_path}",
            f"-DCMAKE_INSTALL_PREFIX={prefix}",
            *dep.cmake_args,
        ],
        check=True,
    )
    subprocess.run(["cmake", "--build", str(build_dir)], check=True)
    subprocess.run(["cmake", "--install", str(build_dir)], check=True)
    stamp.write_text(dep.sha256 + "\n")
    shutil.rmtree(build_dir)
    shutil.rmtree(source.parent)
    return prefix


def provision(work: Path) -> list[Path]:
    return [build(dep, work) for dep in ALL]
