"""Pinned third-party C++ releases, built once per toolchain into a shared prefix."""

from __future__ import annotations

import hashlib
import os
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


@dataclass(frozen=True)
class Dependency:
    name: str
    version: str
    url: str
    sha256: str
    cmake_args: tuple[str, ...]
    # Directory of the top-level CMakeLists.txt inside the release tarball.
    source_subdir: str = "."
    # Extra arguments when building for Windows, for the macOS and Linux steamclients, and for Android.
    windows_args: tuple[str, ...] = ()
    macos_args: tuple[str, ...] = ()
    linux_args: tuple[str, ...] = ()
    android_args: tuple[str, ...] = ()


@dataclass(frozen=True)
class Toolchain:
    """A compiler and target: the host (clang), Windows through llvm-mingw, macOS for the
    steamclient and packages (clang, universal arm64 + x86_64), the Linux steamclient (clang in the
    `tools/containers/linux-steamclient` image, x86_64 or i386), or Android (the NDK's clang)."""

    # Windows architecture ("x86", "x86_64"), or None for the host.
    windows_arch: str | None = None
    macos_universal: bool = False
    # Linux steamclient architecture ("x86_64", "i386"), built in the container.
    linux_arch: str | None = None
    # Android ABI ("arm64-v8a").
    android_abi: str | None = None

    def run(self, command: list[str]) -> None:
        """Runs a build step for this toolchain: on the host, or inside the Linux build image with
        the repository, Lucent and the dependency prefixes at their own paths."""
        if self.linux_arch is not None:
            command = _in_linux_image(command)
        subprocess.run(command, check=True)

    def tag(self) -> str:
        if self.linux_arch is not None:
            return f"linux-{self.linux_arch}-{_linux_image_id()}"
        if self.android_abi is not None:
            return f"ndk{NDK_VERSION}-{self.android_abi}-api{ANDROID_API}"
        if self.macos_universal:
            return f"clang{_clang_major(APPLE_CLANGXX)}-macos-universal"
        if self.windows_arch is None:
            return f"clang{_clang_major('clang++')}"
        return f"llvm-mingw{LLVM_MINGW_VERSION}-{self.windows_arch}"

    def cmake_args(self) -> list[str]:
        if self.linux_arch == "i386":
            toolchain = ROOT / "cmake" / "toolchains" / "linux-i386-clang.cmake"
            return [f"-DCMAKE_TOOLCHAIN_FILE={toolchain}"]
        if self.linux_arch is not None:
            return ["-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++"]
        if self.android_abi is not None:
            return [
                f"-DCMAKE_TOOLCHAIN_FILE={ndk_root() / 'build' / 'cmake' / 'android.toolchain.cmake'}",
                f"-DANDROID_ABI={self.android_abi}",
                f"-DANDROID_PLATFORM=android-{ANDROID_API}",
                "-DANDROID_STL=c++_static",
                "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON",
                # The toolchain file looks for packages in its own sysroot only.
                "-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH",
                "-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=BOTH",
                "-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=BOTH",
            ]
        if self.macos_universal:
            # Many Mac ports are Intel-only and run under Rosetta; native ones are arm64.
            return [
                f"-DCMAKE_C_COMPILER={APPLE_CLANG}",
                f"-DCMAKE_CXX_COMPILER={APPLE_CLANGXX}",
                "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64",
                f"-DCMAKE_OSX_DEPLOYMENT_TARGET={MACOS_DEPLOYMENT_TARGET}",
            ]
        if self.windows_arch is None:
            return ["-DCMAKE_C_COMPILER=clang", "-DCMAKE_CXX_COMPILER=clang++"]
        toolchain = ROOT / "cmake" / "toolchains" / "windows-llvm-mingw.cmake"
        return [
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain}",
            f"-DFUMAROLE_WINDOWS_ARCH={self.windows_arch}",
            f"-DFUMAROLE_LLVM_MINGW_ROOT={llvm_mingw_root()}",
        ]


# The oldest macOS steamclient.dylib loads on and a package runs on: Ventura 13.3, the first whose libc++ formats floats
# (std::format, which lucent's logging uses).
MACOS_DEPLOYMENT_TARGET = "13.3"
# The universal tree uses Apple's clang by path: a `clang++` that changes between runs (Homebrew's
# llvm on PATH) makes CMake throw the tree's cache away, -D options and all.
APPLE_CLANG = "/usr/bin/clang"
APPLE_CLANGXX = "/usr/bin/clang++"

# clang, lld, libc++ and mingw-w64 for the Windows trees (sha256 as GitHub lists them).
LLVM_MINGW_VERSION = "20261215"
LLVM_MINGW_URL = "https://github.com/mstorsjo/llvm-mingw/releases/download"
_LLVM_MINGW_MACOS = (
    "macos-universal", "b4351e7d29b9b0a706802a29e9006b0c617e06608d8d781d521d463c783bf46c"
)
LLVM_MINGW_RELEASES = {
    ("darwin", "arm64"): _LLVM_MINGW_MACOS,
    ("darwin", "x86_64"): _LLVM_MINGW_MACOS,
    ("linux", "x86_64"): (
        "ubuntu-22.04-x86_64", "7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be"
    ),
    ("linux", "aarch64"): (
        "ubuntu-22.04-aarch64", "8285046ceb5fb848bcdb8db2bdaef075725453b128ab339f8d4498140dd62eb5"
    ),
}

# The NDK openSU's APK is built with, and the oldest Android it runs on.
NDK_VERSION = "28.2.13676358"
ANDROID_API = 28

HOST = Toolchain()
MACOS_UNIVERSAL = Toolchain(macos_universal=True)
WINDOWS_X86 = Toolchain("x86")
WINDOWS_X64 = Toolchain("x86_64")
LINUX_X64 = Toolchain(linux_arch="x86_64")
LINUX_I386 = Toolchain(linux_arch="i386")
ANDROID_ARM64 = Toolchain(android_abi="arm64-v8a")

LINUX_CONTAINERFILE = ROOT / "tools" / "containers" / "linux-steamclient" / "Containerfile"
LUCENT_ROOT = Path.home() / "repo" / "lucent"
PLAIN_PATHS = ROOT / "cmake" / "PlainPaths.cmake"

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
    # The host build's protoc generates the code; the runtime is all Windows needs.
    windows_args=("-Dprotobuf_BUILD_PROTOC_BINARIES=OFF",),
    android_args=("-Dprotobuf_BUILD_PROTOC_BINARIES=OFF",),
    macos_args=("-Dprotobuf_BUILD_PROTOC_BINARIES=OFF",),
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

ZLIB = Dependency(
    name="zlib",
    version="1.3.2",
    url="https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz",
    sha256="bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16",
    cmake_args=("-DZLIB_BUILD_TESTING=OFF", "-DZLIB_BUILD_SHARED=OFF", "-DZLIB_BUILD_STATIC=ON"),
)

MBEDTLS = Dependency(
    name="mbedtls",
    version="3.6.8",
    url="https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2",
    sha256="bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b",
    cmake_args=(
        "-DENABLE_TESTING=OFF",
        "-DENABLE_PROGRAMS=OFF",
        "-DUSE_SHARED_MBEDTLS_LIBRARY=OFF",
        "-DUSE_STATIC_MBEDTLS_LIBRARY=ON",
    ),
)

CURL = Dependency(
    name="curl",
    version="8.22.0",
    url="https://github.com/curl/curl/releases/download/curl-8_22_0/curl-8.22.0.tar.gz",
    sha256="d54dd598bf05927a726deb38df31c6a255ba83ff1de57c5d1464dac3ed8f44a1",
    cmake_args=(
        "-DBUILD_CURL_EXE=OFF",
        "-DBUILD_STATIC_LIBS=ON",
        "-DBUILD_TESTING=OFF",
        "-DBUILD_EXAMPLES=OFF",
        "-DBUILD_LIBCURL_DOCS=OFF",
        "-DBUILD_MISC_DOCS=OFF",
        "-DENABLE_CURL_MANUAL=OFF",
        "-DENABLE_WEBSOCKETS=ON",
        "-DCURL_USE_LIBPSL=OFF",
        "-DCURL_USE_LIBSSH2=OFF",
        "-DUSE_LIBIDN2=OFF",
        "-DUSE_NGHTTP2=OFF",
        "-DCURL_BROTLI=OFF",
        "-DCURL_ZSTD=OFF",
        "-DCURL_ZLIB=OFF",
    ),
    windows_args=("-DCURL_USE_SCHANNEL=ON",),
    # Secure Transport is gone from curl (8.15); mbedTLS builds universal with CMake. Its CA
    # certificates are macOS's bundle.
    # Every distribution has /etc/ssl/certs/ca-certificates.crt (Fedora links its bundle there).
    linux_args=(
        "-DCURL_USE_MBEDTLS=ON",
        "-DCURL_USE_OPENSSL=OFF",
        "-DCURL_CA_BUNDLE=/etc/ssl/certs/ca-certificates.crt",
        "-DCURL_CA_PATH=none",
        "-DCURL_DISABLE_LDAP=ON",
    ),
    macos_args=(
        "-DCURL_USE_MBEDTLS=ON",
        "-DCURL_USE_OPENSSL=OFF",
        "-DCURL_CA_BUNDLE=/etc/ssl/cert.pem",
        "-DCURL_CA_PATH=none",
        "-DCURL_DISABLE_LDAP=ON",
    ),
    # Android has a folder of certificates, whose place depends on its version (src/net/tls_roots.h).
    android_args=(
        "-DCURL_USE_MBEDTLS=ON",
        "-DCURL_USE_OPENSSL=OFF",
        "-DCURL_CA_BUNDLE=none",
        "-DCURL_CA_PATH=none",
        "-DCURL_DISABLE_LDAP=ON",
    ),
)

LIBPNG = Dependency(
    name="libpng",
    version="1.6.59",
    url="https://github.com/pnggroup/libpng/archive/refs/tags/v1.6.59.tar.gz",
    sha256="2540302a1844ad2b2b501977abecfa850f265f97b78f065a712ab4074a89f5b5",
    cmake_args=("-DPNG_SHARED=OFF", "-DPNG_STATIC=ON", "-DPNG_TESTS=OFF", "-DPNG_TOOLS=OFF"),
    # Its build picks one processor's code for both halves of a universal library.
    macos_args=("-DPNG_HARDWARE_OPTIMIZATIONS=OFF",),
)

QRENCODE = Dependency(
    name="libqrencode",
    version="4.1.1",
    url="https://github.com/fukuchi/libqrencode/archive/refs/tags/v4.1.1.tar.gz",
    sha256="5385bc1b8c2f20f3b91d258bf8ccc8cf62023935df2d2676b5b67049f31a049c",
    cmake_args=("-DWITH_TOOLS=OFF", "-DWITH_TESTS=OFF", "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"),
)

# What each toolchain needs: the host build links the system's curl and zlib; the
# Windows steamclient carries its own.
HOST_DEPS = (ABSEIL, PROTOBUF, XZ, ZSTD, MBEDTLS)
WINDOWS_DEPS = (ZLIB, ABSEIL, PROTOBUF, CURL, XZ, ZSTD, MBEDTLS)
MACOS_STEAMCLIENT_DEPS = (ZLIB, MBEDTLS, ABSEIL, PROTOBUF, CURL, XZ, ZSTD)
# The Linux steamclient carries its own too, protoc included (it runs in the build image).
LINUX_STEAMCLIENT_DEPS = (ZLIB, MBEDTLS, ABSEIL, PROTOBUF, CURL, XZ, ZSTD)
# The program in a package carries the same and draws the sign-in code.
STANDALONE_DEPS = (*LINUX_STEAMCLIENT_DEPS, LIBPNG, QRENCODE)


def _linux_image_id() -> str:
    """The build image's tag: the Containerfile's hash, so a changed image rebuilds the prefix."""
    return hashlib.sha256(LINUX_CONTAINERFILE.read_bytes()).hexdigest()[:12]


def _linux_image() -> str:
    """The Linux build image, built from its Containerfile the first time it is asked for."""
    if shutil.which("podman") is None:
        raise SystemExit(
            "The Linux steamclient builds in a podman image; install podman "
            "(`sudo dnf install podman` on Fedora, `sudo apt install podman` on Debian/Ubuntu)."
        )
    image = f"localhost/fumarole-linux-steamclient:{_linux_image_id()}"
    exists = subprocess.run(["podman", "image", "exists", image])
    if exists.returncode != 0:
        subprocess.run(
            ["podman", "build", "-t", image, "-f", str(LINUX_CONTAINERFILE),
             str(LINUX_CONTAINERFILE.parent)],
            check=True,
        )
    return image


def _in_linux_image(command: list[str]) -> list[str]:
    mounts: list[str] = []
    for path in (ROOT, LUCENT_ROOT, _prefix_base()):
        path.mkdir(parents=True, exist_ok=True)
        mounts += ["-v", f"{path}:{path}"]
    return [
        "podman", "run", "--rm", "--userns=keep-id", "--security-opt", "label=disable",
        # A build that was given a share of the machine keeps to it in the container.
        "--env", "CMAKE_BUILD_PARALLEL_LEVEL",
        *mounts, "-w", str(ROOT), _linux_image(), *command,
    ]


def ndk_root() -> Path:
    """The pinned Android NDK in the Android SDK (ANDROID_HOME)."""
    sdk = Path(os.environ.get("ANDROID_HOME") or Path.home() / ".local" / "share" / "android")
    root = sdk / "ndk" / NDK_VERSION
    if not root.is_dir():
        raise SystemExit(
            f"no Android NDK at {root}; install it with "
            f'`sdkmanager --sdk_root={sdk} "ndk;{NDK_VERSION}"`, or name the SDK in ANDROID_HOME'
        )
    return root


def llvm_mingw_root() -> Path:
    """The pinned llvm-mingw release for this host, downloaded the first time it is asked for."""
    host = (sys.platform, platform.machine())
    if host not in LLVM_MINGW_RELEASES:
        raise SystemExit(f"llvm-mingw {LLVM_MINGW_VERSION} has no release for {' '.join(host)}")
    name, sha256 = LLVM_MINGW_RELEASES[host]
    root = _prefix_base() / f"llvm-mingw-{LLVM_MINGW_VERSION}"
    if not root.exists():
        url = f"{LLVM_MINGW_URL}/{LLVM_MINGW_VERSION}/llvm-mingw-{LLVM_MINGW_VERSION}-ucrt-{name}.tar.xz"
        with tempfile.TemporaryDirectory(dir=_prefix_base()) as work:
            archive = _fetch(url, sha256, Path(work) / "download")
            _extract(archive, Path(work) / "release").rename(root)
    return root


def llvm_mingw_licences() -> str:
    """The licences of what llvm-mingw links into the Windows binaries: LLVM's libc++, libunwind and
    compiler-rt, and mingw-w64's runtime and winpthreads."""
    root = llvm_mingw_root()
    mingw = root / "x86_64-w64-mingw32" / "share" / "mingw32"
    texts = (
        root / "LICENSE.TXT",
        mingw / "COPYING.MinGW-w64-runtime.txt",
        mingw / "COPYING.winpthreads.txt",
    )
    return "\n\n".join(text.read_text(errors="replace").strip() for text in texts)


def _clang_major(compiler: str) -> str:
    out = subprocess.run([compiler, "--version"], check=True, capture_output=True, text=True)
    return out.stdout.split("version", 1)[1].split()[0].split(".")[0]


def _prefix_base() -> Path:
    base = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(base) / "fumarole-deps"


def prefix_root(toolchain: Toolchain) -> Path:
    return _prefix_base() / toolchain.tag()


def prefix_of(dep: Dependency, toolchain: Toolchain) -> Path:
    return prefix_root(toolchain) / f"{dep.name}-{dep.version}"


def plain_path_args() -> list[str]:
    """CMake arguments that keep this machine's folders out of what is built (cmake/PlainPaths.cmake)."""
    folders = {ROOT: "fumarole", LUCENT_ROOT: "lucent", _prefix_base(): "deps"}
    return [
        f"-DCMAKE_PROJECT_INCLUDE={PLAIN_PATHS}",
        "-DFUMAROLE_PLAIN_PATHS=" + ";".join(f"{folder}={name}" for folder, name in folders.items()),
    ]


def _recipe(dep: Dependency) -> str:
    """What a built prefix was made from; another one is built again."""
    return f"{dep.sha256} {hashlib.sha256(PLAIN_PATHS.read_bytes()).hexdigest()}\n"


def _fetch(url: str, sha256: str, into: Path) -> Path:
    into.mkdir(parents=True, exist_ok=True)
    archive = into / Path(url).name
    if not archive.exists():
        tmp = archive.with_suffix(".part")
        with urllib.request.urlopen(url) as response, tmp.open("wb") as out:
            shutil.copyfileobj(response, out)
        tmp.rename(archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != sha256:
        archive.unlink()
        raise RuntimeError(f"{archive.name}: sha256 {digest} != pinned {sha256}")
    return archive


def _download(dep: Dependency, into: Path) -> Path:
    return _fetch(dep.url, dep.sha256, into)


def _extract(archive: Path, into: Path) -> Path:
    if into.exists():
        shutil.rmtree(into)
    into.mkdir(parents=True)
    with tarfile.open(archive) as tar:
        tar.extractall(into, filter="data")
    (top,) = list(into.iterdir())
    return top


def licences(dep: Dependency, work: Path) -> str:
    """The licence texts at the top of a dependency's release."""
    texts = []
    with tarfile.open(_download(dep, work / "downloads")) as tar:
        for member in tar.getmembers():
            parts = Path(member.name).parts
            if len(parts) == 2 and member.isfile() and parts[1].upper().startswith(("LICENSE", "COPYING")):
                texts.append(tar.extractfile(member).read().decode("utf-8", "replace").strip())
    if not texts:
        raise SystemExit(f"{dep.name} {dep.version} has no licence file at its top")
    return "\n\n".join(texts)


def build(dep: Dependency, toolchain: Toolchain, deps: tuple[Dependency, ...], work: Path) -> Path:
    prefix = prefix_of(dep, toolchain)
    stamp = prefix / ".fumarole-built"
    if stamp.exists() and stamp.read_text() == _recipe(dep):
        return prefix
    archive = _download(dep, work / "downloads")
    source = _extract(archive, work / "src" / toolchain.tag() / dep.name)
    build_dir = work / "build" / toolchain.tag() / dep.name
    if build_dir.exists():
        shutil.rmtree(build_dir)
    prefix_path = ";".join(str(prefix_of(d, toolchain)) for d in deps if d != dep)
    if toolchain.macos_universal:
        extra = dep.macos_args
    elif toolchain.linux_arch:
        extra = dep.linux_args
    elif toolchain.windows_arch:
        extra = dep.windows_args
    elif toolchain.android_abi:
        extra = dep.android_args
    else:
        extra = ()
    toolchain.run(
        [
            "cmake", "-S", str(source / dep.source_subdir), "-B", str(build_dir), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            *toolchain.cmake_args(),
            *plain_path_args(),
            "-DCMAKE_CXX_STANDARD=20",
            "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
            "-DCMAKE_CXX_VISIBILITY_PRESET=hidden",
            "-DCMAKE_VISIBILITY_INLINES_HIDDEN=ON",
            "-DBUILD_SHARED_LIBS=OFF",
            f"-DCMAKE_PREFIX_PATH={prefix_path}",
            f"-DCMAKE_INSTALL_PREFIX={prefix}",
            *dep.cmake_args,
            *extra,
        ]
    )
    toolchain.run(["cmake", "--build", str(build_dir)])
    toolchain.run(["cmake", "--install", str(build_dir)])
    stamp.write_text(_recipe(dep))
    shutil.rmtree(build_dir)
    shutil.rmtree(source.parent)
    return prefix


def provision(toolchain: Toolchain, work: Path, standalone: bool = False) -> list[Path]:
    if standalone:
        deps = STANDALONE_DEPS
    elif toolchain.macos_universal:
        deps = MACOS_STEAMCLIENT_DEPS
    elif toolchain.linux_arch:
        deps = LINUX_STEAMCLIENT_DEPS
    elif toolchain.windows_arch:
        deps = WINDOWS_DEPS
    else:
        deps = HOST_DEPS
    return [build(dep, toolchain, deps, work) for dep in deps]
