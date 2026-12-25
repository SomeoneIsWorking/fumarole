"""Shows the Workshop a game sees: Steamworks' flat API over fumarole's Linux steamclient.

Runs itself as the game under `fumarole steam-host` with the app's id, loads a game's own 64-bit
libsteam_api.so and prints what ISteamUGC and ISteamRemoteStorage answer: each subscribed item with
its state, folder and details, the older interface's list and details, one item read through its
upload handle, and one page of the app's Workshop. One Steam sign-in. The app's items come from the
data directory (FUMAROLE_DATA_DIR), so run `fumarole workshop sync <appid>` first.

`--subscribe ITEM` also subscribes to an item the account does not have, waits for it to install,
and unsubscribes again.
"""

from __future__ import annotations

import argparse
import ctypes as c
import os
import subprocess
import sys
import tempfile
import time
from collections.abc import Callable
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build" / "agent" / "src"
RESULT_TIMEOUT = 60.0
INSTALL_TIMEOUT = 300.0
SHOWN_ITEMS = 5

CALL_COMPLETED = 703
ITEM_INSTALLED = 3405
DOWNLOAD_RESULT = 3406


class Packed(c.Structure):
    """A Steamworks struct as Linux lays it out."""


def packed(name: str, *fields: tuple[str, type]) -> type[Packed]:
    return type(name, (Packed,), {"_pack_": 4, "_layout_": "ms", "_fields_": list(fields)})


CallbackMessage = packed("CallbackMessage", ("user", c.c_int32), ("id", c.c_int32),
                         ("data", c.c_void_p), ("size", c.c_int32))
CallCompleted = packed("CallCompleted", ("call", c.c_uint64), ("id", c.c_int32),
                       ("size", c.c_uint32))
QueryCompleted = packed("QueryCompleted", ("query", c.c_uint64), ("result", c.c_int32),
                        ("returned", c.c_uint32), ("total", c.c_uint32), ("cached", c.c_bool),
                        ("cursor", c.c_char * 256))
UgcDetails = packed(
    "UgcDetails", ("item", c.c_uint64), ("result", c.c_int32), ("file_type", c.c_int32),
    ("creator_app", c.c_uint32), ("consumer_app", c.c_uint32), ("title", c.c_char * 129),
    ("description", c.c_char * 8000), ("owner", c.c_uint64), ("created", c.c_uint32),
    ("updated", c.c_uint32), ("added", c.c_uint32), ("visibility", c.c_int32),
    ("banned", c.c_bool), ("accepted", c.c_bool), ("tags_cut", c.c_bool), ("tags", c.c_char * 1025),
    ("file", c.c_uint64), ("preview_file", c.c_uint64), ("file_name", c.c_char * 260),
    ("file_size", c.c_int32), ("preview_size", c.c_int32), ("url", c.c_char * 256),
    ("votes_up", c.c_uint32), ("votes_down", c.c_uint32), ("score", c.c_float),
    # `total_size` is written for STEAMUGC_INTERFACE_VERSION020 and later.
    ("children", c.c_uint32), ("total_size", c.c_uint64))
SubscribedFiles = packed("SubscribedFiles", ("result", c.c_int32), ("returned", c.c_int32),
                         ("total", c.c_int32), ("items", c.c_uint64 * 50),
                         ("times", c.c_uint32 * 50))
FileDetails = packed(
    "FileDetails", ("result", c.c_int32), ("item", c.c_uint64), ("creator_app", c.c_uint32),
    ("consumer_app", c.c_uint32), ("title", c.c_char * 129), ("description", c.c_char * 8000),
    ("file", c.c_uint64), ("preview_file", c.c_uint64), ("owner", c.c_uint64),
    ("created", c.c_uint32), ("updated", c.c_uint32), ("visibility", c.c_int32),
    ("banned", c.c_bool), ("tags", c.c_char * 1025), ("tags_cut", c.c_bool),
    ("file_name", c.c_char * 260), ("file_size", c.c_int32), ("preview_size", c.c_int32),
    ("url", c.c_char * 256), ("file_type", c.c_int32), ("accepted", c.c_bool))
DownloadedFile = packed("DownloadedFile", ("result", c.c_int32), ("file", c.c_uint64),
                        ("app", c.c_uint32), ("size", c.c_int32), ("name", c.c_char * 260),
                        ("owner", c.c_uint64))
FileChanged = packed("FileChanged", ("result", c.c_int32), ("item", c.c_uint64))


class SteamApi:
    """A libsteam_api.so's flat API with its callbacks dispatched by hand."""

    def __init__(self, library: Path) -> None:
        self.dll = c.CDLL(str(library))
        self.seen: list[int] = []
        self.done: dict[int, CallCompleted] = {}
        if not self.call("SteamAPI_InitSafe", c.c_bool):
            raise SystemExit("SteamAPI_Init failed")
        self.call("SteamAPI_ManualDispatch_Init", None)
        self.pipe = c.c_int32(self.call("SteamAPI_GetHSteamPipe", c.c_int32))
        self.interfaces = {"ISteamUGC": self.find("SteamAPI_SteamUGC_v"),
                           "ISteamRemoteStorage": self.find("SteamAPI_SteamRemoteStorage_v")}

    def find(self, accessor: str) -> c.c_void_p:
        for version in range(40):
            if hasattr(self.dll, f"{accessor}{version:03}"):
                return c.c_void_p(self.call(f"{accessor}{version:03}", c.c_void_p))
        raise SystemExit(f"no {accessor} in the library")

    def call(self, name: str, returns: type | None, *arguments: object) -> object:
        function = getattr(self.dll, name)
        function.restype = returns
        return function(*arguments)

    def on(self, interface: str, method: str, returns: type | None, *arguments: object) -> object:
        return self.call(f"SteamAPI_{interface}_{method}", returns, self.interfaces[interface],
                         *arguments)

    def pump(self) -> None:
        self.call("SteamAPI_ManualDispatch_RunFrame", None, self.pipe)
        message = CallbackMessage()
        while self.call("SteamAPI_ManualDispatch_GetNextCallback", c.c_bool, self.pipe,
                        c.byref(message)):
            self.seen.append(message.id)
            if message.id == CALL_COMPLETED:
                done = CallCompleted.from_buffer_copy(c.string_at(message.data,
                                                                  c.sizeof(CallCompleted)))
                self.done[done.call] = done
            self.call("SteamAPI_ManualDispatch_FreeLastCallback", None, self.pipe)

    def wait(self, ready: Callable[[], bool], seconds: float, what: str) -> None:
        deadline = time.monotonic() + seconds
        while not ready():
            if time.monotonic() > deadline:
                raise SystemExit(f"{what}: no answer in {seconds:.0f} s")
            self.pump()
            time.sleep(0.02)

    def result(self, call: int, payload: type[Packed], what: str) -> Packed:
        self.wait(lambda: call in self.done, RESULT_TIMEOUT, what)
        done = self.done[call]
        if done.size != c.sizeof(payload):
            raise SystemExit(f"{what}: {done.size} bytes, the struct has {c.sizeof(payload)}")
        out = payload()
        failed = c.c_bool()
        self.call("SteamAPI_ManualDispatch_GetAPICallResult", c.c_bool, self.pipe, c.c_uint64(call),
                  c.byref(out), c.c_int32(done.size), c.c_int32(done.id), c.byref(failed))
        if failed:
            raise SystemExit(f"{what}: failed")
        return out


def text(value: bytes) -> str:
    return value.decode("utf-8", "replace")


def subscribed_items(api: SteamApi) -> list[int]:
    count = api.on("ISteamUGC", "GetNumSubscribedItems", c.c_uint32)
    items = (c.c_uint64 * max(count, 1))()
    count = api.on("ISteamUGC", "GetSubscribedItems", c.c_uint32, items, c.c_uint32(count))
    return list(items[:count])


def install_place(api: SteamApi, item: int) -> tuple[Path, int] | None:
    size, updated = c.c_uint64(), c.c_uint32()
    folder = c.create_string_buffer(4096)
    if not api.on("ISteamUGC", "GetItemInstallInfo", c.c_bool, c.c_uint64(item), c.byref(size),
                  folder, c.c_uint32(len(folder)), c.byref(updated)):
        return None
    return Path(text(folder.value)), size.value


def run_query(api: SteamApi, query: int, what: str) -> list[UgcDetails]:
    handle = c.c_uint64(query)
    call = api.on("ISteamUGC", "SendQueryUGCRequest", c.c_uint64, handle)
    done = api.result(call, QueryCompleted, what)
    print(f"{what}: EResult {done.result}, {done.returned} of {done.total}")
    found = []
    for index in range(min(done.returned, SHOWN_ITEMS)):
        details = UgcDetails()
        preview = c.create_string_buffer(1024)
        api.on("ISteamUGC", "GetQueryUGCResult", c.c_bool, handle, c.c_uint32(index),
               c.byref(details))
        api.on("ISteamUGC", "GetQueryUGCPreviewURL", c.c_bool, handle, c.c_uint32(index), preview,
               c.c_uint32(len(preview)))
        print(f"  {details.item} {text(details.title)!r} {details.file_size} bytes, "
              f"{details.votes_up} up, preview {'yes' if preview.value else 'no'}")
        found.append(details)
    api.on("ISteamUGC", "ReleaseQueryUGCRequest", c.c_bool, handle)
    return found


def show_ugc(api: SteamApi, app: int) -> None:
    items = subscribed_items(api)
    print(f"ISteamUGC: {len(items)} subscribed items")
    for item in items:
        state = api.on("ISteamUGC", "GetItemState", c.c_uint32, c.c_uint64(item))
        place = install_place(api, item)
        here = "not here"
        if place is not None:
            folder = place[0]
            files = [folder] if folder.is_file() else [p for p in folder.rglob("*") if p.is_file()]
            here = f"{len(files)} files, {sum(p.stat().st_size for p in files)} of {place[1]} bytes"
        print(f"  {item} state {state}, {here}")
    if items:
        ids = (c.c_uint64 * len(items))(*items)
        query = api.on("ISteamUGC", "CreateQueryUGCDetailsRequest", c.c_uint64, ids,
                       c.c_uint32(len(items)))
        run_query(api, query, "details of the subscribed items")
    query = api.on("ISteamUGC", "CreateQueryAllUGCRequestPage", c.c_uint64, c.c_int32(0),
                   c.c_int32(0), c.c_uint32(app), c.c_uint32(app), c.c_uint32(1))
    run_query(api, query, "the app's Workshop by votes, page 1")


def show_remote_storage(api: SteamApi) -> None:
    call = api.on("ISteamRemoteStorage", "EnumerateUserSubscribedFiles", c.c_uint64, c.c_uint32(0))
    files = api.result(call, SubscribedFiles, "EnumerateUserSubscribedFiles")
    print(f"ISteamRemoteStorage: EResult {files.result}, {files.returned} of {files.total} "
          "subscribed files")
    if files.returned == 0:
        return
    item = files.items[0]
    call = api.on("ISteamRemoteStorage", "GetPublishedFileDetails", c.c_uint64, c.c_uint64(item),
                  c.c_uint32(0))
    details = api.result(call, FileDetails, "GetPublishedFileDetails")
    print(f"  {details.item} {text(details.title)!r} EResult {details.result}, "
          f"{details.file_size} bytes")
    place = install_place(api, item)
    if place is None or not place[0].is_file():
        print("  not a single uploaded file: no UGCDownload")
        return
    call = api.on("ISteamRemoteStorage", "UGCDownload", c.c_uint64, c.c_uint64(details.file),
                  c.c_uint32(0))
    got = api.result(call, DownloadedFile, "UGCDownload")
    data = c.create_string_buffer(max(got.size, 1))
    read = api.on("ISteamRemoteStorage", "UGCRead", c.c_int32, c.c_uint64(details.file), data,
                  c.c_int32(got.size), c.c_uint32(0), c.c_int32(0))
    same = data.raw[:max(read, 0)] == place[0].read_bytes()
    print(f"  UGCDownload EResult {got.result}, UGCRead {read} bytes, "
          f"{'the same as' if same else 'NOT'} the installed file")


def subscribe_and_back(api: SteamApi, item: int) -> None:
    if item in subscribed_items(api):
        raise SystemExit(f"the account already has {item}; left alone")
    call = api.on("ISteamUGC", "SubscribeItem", c.c_uint64, c.c_uint64(item))
    print(f"SubscribeItem: EResult {api.result(call, FileChanged, 'SubscribeItem').result}")
    try:
        api.wait(lambda: DOWNLOAD_RESULT in api.seen, INSTALL_TIMEOUT, "the item's download")
        state = api.on("ISteamUGC", "GetItemState", c.c_uint32, c.c_uint64(item))
        print(f"  ItemInstalled_t {'posted' if ITEM_INSTALLED in api.seen else 'NOT posted'}, "
              f"state {state}, subscribed {item in subscribed_items(api)}, "
              f"place {install_place(api, item) is not None}")
    finally:
        call = api.on("ISteamUGC", "UnsubscribeItem", c.c_uint64, c.c_uint64(item))
        result = api.result(call, FileChanged, "UnsubscribeItem").result
        print(f"UnsubscribeItem: EResult {result}, subscribed {item in subscribed_items(api)}")


def client(library: Path, app: int, subscribe: int | None) -> None:
    api = SteamApi(library)
    show_ugc(api, app)
    show_remote_storage(api)
    if subscribe is not None:
        subscribe_and_back(api, subscribe)
    api.call("SteamAPI_Shutdown", None)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("app_id", type=int)
    parser.add_argument("steam_api", type=Path, help="a 64-bit libsteam_api.so, SDK 1.55 or later")
    parser.add_argument("--subscribe", type=int, metavar="ITEM")
    parser.add_argument("--log", type=Path, help="fumarole's log")
    parser.add_argument("--as-game", action="store_true", help=argparse.SUPPRESS)
    options = parser.parse_args()
    if options.as_game:
        client(options.steam_api, options.app_id, options.subscribe)
        return 0
    app = str(options.app_id)
    env = {**os.environ, "SteamAppId": app, "SteamGameId": app}
    if options.log:
        env["FUMAROLE_LOG_FILE"] = str(options.log.resolve())
    game = [sys.executable, str(Path(__file__).resolve()), app, str(options.steam_api.resolve()),
            "--as-game"]
    if options.subscribe is not None:
        game += ["--subscribe", str(options.subscribe)]
    with tempfile.TemporaryDirectory(prefix="workshop-probe-", dir=ROOT / "scratch") as home:
        host = [str(BUILD / "fumarole"), "steam-host", "--steam-dir", str(BUILD / "linux"),
                "--home", home, "--", *game]
        return subprocess.run(host, env=env, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
