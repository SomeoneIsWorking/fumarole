"""Interface slot tables from Ghidra decompiles of games' Valve steam_api.dll (x86).

Each `SteamAPI_<Interface>_<Method>` export of the flat API is a thunk that calls slot N of the
interface's vtable with the method's arguments. The thunk gives the slot, the stack bytes the
method pops (x86 thiscall) and whether it returns a struct through a hidden pointer. Thunks that
the linker folded together list every export name they stand for.

Each SDK's dll serves one version per interface. Older dlls (SteamClient017 era) have no
per-version accessors and use the 1.32 table below; newer ones export `SteamAPI_Steam<Name>_vNNN`
accessors, matched to the version strings in the dll. A version seen in several SDKs must have the
same slots in each.

Usage: flat_api.py <out.h> <label>=<decompile.c>:<steam_api.dll> [...]
where each decompile is DecompileMatching.java `methods '.*'` output (ghidra-re skill).
"""

from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# The SteamClient017-era dll's versions; it has no accessors to read them from.
LEGACY_VERSIONS = {
    "ISteamClient": "SteamClient017",
    "ISteamUser": "SteamUser018",
    "ISteamFriends": "SteamFriends015",
    "ISteamUtils": "SteamUtils007",
    "ISteamMatchmaking": "SteamMatchMaking009",
    "ISteamMatchmakingServers": "SteamMatchMakingServers002",
    "ISteamUserStats": "STEAMUSERSTATS_INTERFACE_VERSION011",
    "ISteamApps": "STEAMAPPS_INTERFACE_VERSION007",
    "ISteamNetworking": "SteamNetworking005",
    "ISteamRemoteStorage": "STEAMREMOTESTORAGE_INTERFACE_VERSION012",
    "ISteamScreenshots": "STEAMSCREENSHOTS_INTERFACE_VERSION002",
    "ISteamHTTP": "STEAMHTTP_INTERFACE_VERSION002",
    "ISteamUnifiedMessages": "STEAMUNIFIEDMESSAGES_INTERFACE_VERSION001",
    "ISteamController": "STEAMCONTROLLER_INTERFACE_VERSION",
    "ISteamUGC": "STEAMUGC_INTERFACE_VERSION003",
    "ISteamAppList": "STEAMAPPLIST_INTERFACE_VERSION001",
    "ISteamMusic": "STEAMMUSIC_INTERFACE_VERSION001",
    "ISteamMusicRemote": "STEAMMUSICREMOTE_INTERFACE_VERSION001",
    "ISteamHTMLSurface": "STEAMHTMLSURFACE_INTERFACE_VERSION_002",
    "ISteamInventory": "STEAMINVENTORY_INTERFACE_V001",
    "ISteamVideo": "STEAMVIDEO_INTERFACE_V001",
    "ISteamGameServer": "SteamGameServer012",
    "ISteamGameServerStats": "SteamGameServerStats001",
}
# Version strings whose stem is not `Steam<Name>`.
STEM_ALIASES = {"steammatchgamesearch": "steamgamesearch"}

ACCESSOR = re.compile(r"\bSteamAPI_Steam(\w+?)(?:_SteamAPI)?_v(\d{3})\b")
VERSION_STRING = re.compile(rb"(?i)steam[a-z]+(?:_interface_v(?:ersion)?_?)?\d{3}")


def version_strings(dll: bytes) -> list[str]:
    return sorted({m.group().decode() for m in VERSION_STRING.finditer(dll)})


def stem(version: str) -> str:
    lowered = re.sub(r"_interface_v(ersion)?_?", "", version.lower())
    lowered = lowered.rstrip("0123456789")
    return STEM_ALIASES.get(lowered, lowered)


def versions_of(decompile: str, dll: bytes) -> dict[str, str]:
    accessors = {(name, number) for name, number in ACCESSOR.findall(decompile)}
    if not accessors:
        return LEGACY_VERSIONS
    strings = version_strings(dll)
    versions = {}
    for name, number in accessors:
        if name.startswith("GameServer") and name not in ("GameServer", "GameServerStats"):
            continue  # game server copies of user interfaces (SteamGameServerUGC_v016)
        matches = [s for s in strings if s.endswith(number) and stem(s) == "steam" + name.lower()]
        if len(matches) != 1:
            raise ValueError(f"accessor Steam{name}_v{number}: version strings {matches}")
        versions["ISteam" + name] = matches[0]
    clients = [s for s in strings if stem(s) == "steamclient"]
    versions["ISteamClient"] = max(clients)
    return versions


EXPORT = re.compile(r"0x[0-9a-f]+\s+\d+\s+SteamAPI_(I\w+?)_(\w+)")
# (**(code **)(*param_1 + 0x24))(args) or (**(code **)*param_1)(args): a vtable slot call on the
# interface pointer (param_2 when the flat function itself returns a struct through param_1).
CALL = re.compile(
    r"\(\*\*\(code \*\*\)(?:\(\*(param_\d+) \+ (0x[0-9a-f]+|\d+)\)|\*(param_\d+))\)\s*\("
)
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


def parse(text: str, versions: dict[str, str]) -> Interfaces:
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
        index = int(call.group(2), 0) // 4 if call.group(2) else 0
        signature = block.split("{", 1)[0]
        sizes = {
            name: (2 if kind in ("undefined8", "ulonglong", "longlong") else 1)
            for kind, name in PARAM.findall(signature)
        }
        # Parameters before the interface pointer are the flat function's own return slot.
        own = {f"param_{n}" for n in range(1, int(self_param.split("_")[1]) + 1)}
        args = call_arguments(block, call.end())
        # A local's address first: the method returns a struct through it.
        struct_return = bool(args) and (args[0].startswith("local_") or "&" in args[0])
        words = sum(sizes.get(a, 1) for a in args)
        declared = sum(size for name, size in sizes.items() if name not in own)
        literal = sum(1 for a in args[1 if struct_return else 0 :] if not a.startswith("param_"))
        forwards = literal == 0 and all(
            RETURN_FORWARD.fullmatch(r.strip()) for r in RETURN.findall(block)
        )
        if forwards and declared + (1 if struct_return else 0) != words:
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


def merge(into: Interfaces, more: Interfaces) -> None:
    """Adds an SDK's interfaces; a version both list must agree slot for slot in shape.

    Newer flat APIs name overloads apart (GetUserStat0 became GetUserStatFloat); the later name
    is kept.
    """
    for key, slots in more.items():
        if key in into:
            shape = {i: (s.words, s.struct_return) for i, s in slots.items()}
            known = {i: (s.words, s.struct_return) for i, s in into[key].items()}
            if shape != known:
                raise ValueError(f"{key[1]} differs between two steam_api.dll builds")
        into[key] = slots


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
        "// Do not edit; regenerate from decompiles of games' x86 steam_api.dll.",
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
        decompile, dll = paths.rsplit(":", 1)
        text = Path(decompile).read_text()
        merge(interfaces, parse(text, versions_of(text, Path(dll).read_bytes())))
        sources.append(label)
    fill_unexported(interfaces)
    target.write_text(emit(interfaces, sources))
    return 0


if __name__ == "__main__":
    sys.exit(main())
