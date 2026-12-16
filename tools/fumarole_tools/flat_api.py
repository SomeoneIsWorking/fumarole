"""Interface slot tables from Ghidra decompiles of games' Valve steam_api.dll and steam_api64.dll.

Each `SteamAPI_<Interface>_<Method>` export of the flat API is a thunk that calls slot N of the
interface's vtable with the method's arguments. The thunk gives the slot, the stack bytes the
method pops (x86 thiscall) and whether it returns a struct through a hidden pointer. Thunks that
the linker folded together list every export name they stand for. A 64-bit dll's thunks give the
slot (offset / 8) and struct return but not x86 stack words; its slots get -1 unless an x86 dll
gave the same version.

Each SDK's dll serves one version per interface, named by the version strings in the dll; newer
dlls also export `SteamAPI_Steam<Name>_vNNN` accessors that
pick among them. A version seen in several SDKs must have the same slots in each.

A dll of SDK 1.4x names few of its versions as plain strings; the game's own code that requests
them does (an engine's executable, a .NET wrapper such as Facepunch.Steamworks), so its file can
follow the dll after a `+`: its version strings, ASCII or UTF-16, count as the dll's.

Usage: flat_api.py <out.h> <label>=<decompile.c>:<steam_api.dll>[+<game file>] [...]
where each decompile is DecompileMatching.java `methods '.*'` output (ghidra-re skill).
"""

from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# Version strings whose stem is not `Steam<Name>`.
STEM_ALIASES = {"steammatchgamesearch": "steamgamesearch"}

EXPORT = re.compile(r"0x[0-9a-f]+\s+\d+\s+SteamAPI_(I\w+?)_(\w+)")
ACCESSOR = re.compile(r"\bSteamAPI_Steam(\w+?)(?:_SteamAPI)?_v(\d{3})\b")
# Engine folder names such as UE's Steamv142.
NOT_A_VERSION = re.compile(r"(?i)steamv\d+$")
VERSION_STRING = re.compile(rb"(?i)steam[a-z]+(?:_interface_v(?:ersion)?_?\d{0,3}|\d{3})")


WIDE_RUN = re.compile(rb"(?:[A-Za-z0-9_]\x00){6,}")


def version_strings(dll: bytes) -> list[str]:
    return sorted({m.group().decode() for m in VERSION_STRING.finditer(dll)})


def named_versions(data: bytes, steam_api: bool) -> set[str]:
    """Version strings in any binary, ASCII and UTF-16 (.NET string literals). Outside a
    steam_api dll, a name without a number is a wrapper's constant name or a folder, not a
    version string."""
    wide = b" ".join(run.replace(b"\x00", b"") for run in WIDE_RUN.findall(data))
    versions = set(version_strings(data)) | set(version_strings(wide))
    return {v for v in versions if steam_api or (v[-1].isdigit() and not NOT_A_VERSION.match(v))}


def stem(version: str) -> str:
    lowered = re.sub(r"_interface_v(ersion)?_?", "", version.lower())
    lowered = lowered.rstrip("0123456789")
    return STEM_ALIASES.get(lowered, lowered)


def versions_of(decompile: str, strings: list[str]) -> dict[str, str]:
    """Flat family to the version string this dll serves it as.

    Newer dlls name the version number in an accessor; otherwise the family's one version string
    in the dll is the version. A family the dll names no version for is left out: the game's own
    headers may be of another SDK.
    """
    accessors = {}
    for name, number in ACCESSOR.findall(decompile):
        if name.startswith("GameServer") and name not in ("GameServer", "GameServerStats"):
            continue  # game server copies of user interfaces (SteamGameServerUGC_v016)
        accessors["ISteam" + name] = number
    families = {name for name, _ in EXPORT.findall(decompile)}
    versions = {}
    for family in families:
        matches = [s for s in strings if stem(s) == "steam" + family[len("ISteam") :].lower()]
        if family in accessors:
            matches = [s for s in matches if s.endswith(accessors[family])]
        if family == "ISteamClient" and matches:
            matches = [max(matches)]  # the dll's own version beside the older one it also tries
        if len(matches) > 1:
            raise ValueError(f"{family}: several version strings {matches}")
        if matches:
            versions[family] = matches[0]
    return versions


# (**(code **)(*param_1 + 0x24))(args) or (**(code **)*param_1)(args): a vtable slot call on the
# interface pointer (param_2 when the flat function itself returns a struct through param_1).
CALL = re.compile(
    r"\(\*\*\(code \*\*\)(?:\(\*(param_\d+) \+ (0x[0-9a-f]+|\d+)\)|\*(param_\d+))\)\s*\("
)
RESULT_POINTER = re.compile(r"\w+ = \(\w+ \*\)\s*$")
RETURN = re.compile(r"\breturn\b([^;]*);")
# What a forwarding thunk returns: nothing, the call's result, or the struct it copied.
RETURN_FORWARD = re.compile(r"|\*?\w+|\(\w+\)\w+")
PARAM = re.compile(r"(\w+)\s+\*?(param_\d+)")


def call_arguments(text: str, start: int) -> list[str]:
    """The comma-separated arguments of the call whose `(` ends just before `start`."""
    depth = 0
    args = [""]
    for c in text[start:]:
        if c == ")" and depth == 0:
            break
        if c == "," and depth == 0:
            args.append("")
            continue
        depth += {"(": 1, ")": -1}.get(c, 0)
        args[-1] += c
    return [a.strip() for a in args if a.strip()]


@dataclass
class Slot:
    method: str
    index: int
    words: int
    struct_return: bool


# (family, version) to slots by index.
Interfaces = dict[tuple[str, str], dict[int, Slot]]


def parse(text: str, versions: dict[str, str], x64: bool) -> Interfaces:
    """Slots per version from the thunks; a 64-bit dll gives no x86 stack words (-1)."""
    interfaces: Interfaces = {}
    pure: dict[tuple[str, int], bool] = {}
    for block in text.split("\n// ==== ")[1:]:
        names = EXPORT.findall(block)
        if not names:
            continue
        call = CALL.search(block)
        if call is None:
            raise ValueError(f"no vtable call in thunk for {names}")
        self_param = call.group(1) or call.group(3)
        offset = int(call.group(2), 0) if call.group(2) else 0
        index = offset // (8 if x64 else 4)
        signature = block.split("{", 1)[0]
        sizes = {
            name: (2 if kind in ("undefined8", "ulonglong", "longlong") else 1)
            for kind, name in PARAM.findall(signature)
        }
        # Parameters before the interface pointer are the flat function's own return slot.
        own = {f"param_{n}" for n in range(1, int(self_param.split("_")[1]) + 1)}
        args = call_arguments(block, call.end())
        if x64 and args and args[0] == self_param:
            args = args[1:]  # x64 passes `this` as the first argument
        # A local's address first: the method returns a struct through it. On x64 a struct passed
        # by value also goes as a local's address, so the call's result must be dereferenced too.
        struct_return = bool(args) and (args[0].startswith("local_") or "&" in args[0])
        if x64:
            struct_return = struct_return and bool(RESULT_POINTER.search(block[: call.start()]))
        words = sum(sizes.get(a, 1) for a in args)
        declared = sum(size for name, size in sizes.items() if name not in own)
        literal = sum(1 for a in args[1 if struct_return else 0 :] if not a.startswith("param_"))
        forwards = literal == 0 and all(
            RETURN_FORWARD.fullmatch(r.strip()) for r in RETURN.findall(block)
        )
        if x64:
            words = -1
        elif forwards and declared + (1 if struct_return else 0) != words:
            raise ValueError(f"{names[0]}: thunk declares {declared} words, passes {words}")
        for interface, method in names:
            if interface not in versions:
                continue
            slots = interfaces.setdefault((interface, versions[interface]), {})
            slot = Slot(method, index, words, struct_return)
            previous = slots.get(index)
            if previous is not None and previous != slot:
                # An inline helper (InitRelayNetworkAccess, IsFakeIPv4) calls another method's slot
                # with a constant or post-processes its result; the method itself only forwards.
                if not forwards:
                    continue
                if pure.get((interface, index), False):
                    raise ValueError(f"{interface} slot {index}: {previous} vs {slot}")
            slots[index] = slot
            pure[(interface, index)] = forwards
    return interfaces


def is_x64(dll: bytes) -> bool:
    pe = int.from_bytes(dll[0x3C:0x40], "little")
    return int.from_bytes(dll[pe + 4 : pe + 6], "little") == 0x8664


def merge(into: Interfaces, more: Interfaces) -> None:
    """Adds an SDK's interfaces; a slot both export must have the same shape.

    A 64-bit dll's slot takes the stack words an x86 dll gave the same slot.

    Newer flat APIs name overloads apart (GetUserStat0 became GetUserStatFloat); the later name
    is kept.
    """
    for key, slots in more.items():
        known = into.setdefault(key, {})
        for index, slot in slots.items():
            if index in known:
                old = known[index]
                if old.struct_return != slot.struct_return or (
                    old.words >= 0 and slot.words >= 0 and old.words != slot.words
                ):
                    raise ValueError(f"{key[1]} slot {index} differs between two dll builds")
                if slot.words < 0:
                    slot = Slot(slot.method, index, old.words, slot.struct_return)
            known[index] = slot


def fill_unexported(interfaces: Interfaces) -> None:
    """Names a slot without a flat export from another version of the same interface.

    Exported names on both sides of a gap must appear in that order in the other version, with
    as many slots between them; the gap then takes those slots (deprecated methods keep their
    place and stack shape when a version adds others).
    """
    for (family, version), slots in interfaces.items():
        size = max(slots) + 1
        missing = [i for i in range(size) if i not in slots]
        for index in missing:
            if index in slots:
                continue
            for (other_family, other_version), other in interfaces.items():
                if other_family != family or other_version == version:
                    continue
                gap = filled_gap(slots, size, index, other)
                if gap is not None:
                    slots.update(gap)
                    break
            else:
                raise ValueError(f"{version} slot {index} has no flat export in any version")


def filled_gap(slots: dict[int, Slot], size: int, index: int, other: dict[int, Slot]):
    names = {slot.method: i for i, slot in other.items()}
    # The nearest exported slots on each side that the other version also has.
    before = index - 1
    while before >= 0 and (before not in slots or slots[before].method not in names):
        before -= 1
    after = index + 1
    while after < size and (after not in slots or slots[after].method not in names):
        after += 1
    other_before = names[slots[before].method] if before >= 0 else -1
    other_after = names[slots[after].method] if after < size else max(other) + 1
    unknown = [i for i in range(before + 1, after) if i not in slots]
    # The other version's slots there that this one does not export under any name.
    exported = {slot.method for slot in slots.values()}
    candidates = [
        other[i]
        for i in range(other_before + 1, other_after)
        if i in other and other[i].method not in exported
    ]
    if len(candidates) != len(unknown):
        return None
    return {
        i: Slot(c.method, i, c.words, c.struct_return)
        for i, c in zip(unknown, candidates, strict=True)
    }


def identifier(family: str, version: str) -> str:
    digits = re.search(r"\d*$", version).group()
    return f"k{family[1:]}{digits}"


def emit(interfaces: Interfaces, sources: list[str]) -> str:
    out = [
        "#pragma once",
        "",
        "// Generated by tools/fumarole_tools/flat_api.py from the flat-API thunks of the",
        "// steam_api.dll of: " + ", ".join(sources) + ".",
        "// Do not edit; regenerate from decompiles of games' steam_api(64).dll.",
        "",
        '#include "steamclient/interface_spec.h"',
        "",
        "namespace fumarole::steamclient::specs {",
        "",
    ]
    names = []
    for family, version in sorted(interfaces):
        slots = interfaces[(family, version)]
        ident = identifier(family, version)
        names.append(ident)
        out.append(f"inline constexpr SlotSpec {ident}Slots[] = {{")
        for index in range(max(slots) + 1):
            slot = slots[index]
            ret = "true" if slot.struct_return else "false"
            out.append(f'    {{"{slot.method}", {slot.words}, {ret}}},')
        out.append("};")
        out.append(
            f'inline constexpr InterfaceSpec {ident}{{"{family}", "{version}", {ident}Slots}};'
        )
        out.append("")
    out.append("inline constexpr const InterfaceSpec* kAll[] = {")
    out.extend(f"    &{ident}," for ident in names)
    out.append("};")
    out.append("")
    out.append("} // namespace fumarole::steamclient::specs")
    out.append("")
    return "\n".join(out)


def main() -> int:
    target = Path(sys.argv[1])
    interfaces: Interfaces = {}
    sources = []
    for argument in sys.argv[2:]:
        label, paths = argument.split("=", 1)
        decompile, files = paths.rsplit(":", 1)
        dll, *game_files = files.split("+")
        text = Path(decompile).read_text()
        data = Path(dll).read_bytes()
        strings = set(version_strings(data))
        for game_file in game_files:
            strings |= named_versions(Path(game_file).read_bytes(), steam_api=False)
        merge(interfaces, parse(text, versions_of(text, sorted(strings)), is_x64(data)))
        sources.append(label)
    fill_unexported(interfaces)
    target.write_text(emit(interfaces, sources))
    return 0


if __name__ == "__main__":
    sys.exit(main())
