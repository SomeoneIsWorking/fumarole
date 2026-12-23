"""Slot tables of old interface versions from the adapter vtables of Valve's steamclient.dll.

Valve's 32-bit steamclient.dll (the Steamworks SDK Redist, appid 1007) serves every interface
version a game may ask for through one adapter class per version. Each adapter slot forwards to a
method of an inner client object (`mov ecx,[ecx+field]; jmp [vtable+offset]`), or for ISteamClient
calls a helper with the family name. Two versions' slots that run the same forwarding function,
or forward to the same inner method, are the same method; a version that interface_specs.h holds
(flat-API verified) names it. A slot that reshapes the call (other words than the reference) is
not named after it. Functions with no inner call are not matched by address: the linker folds
unrelated stubs (`xor al,al; ret 4`) into one.

Words: a slot's own `ret N`; for a slot that tail jumps, the words the adapters push when they
call the same inner method, or a reference's words for a slot that tail jumps to it, when all of
those agree.

ISteamUGC's adapters answer the query getters themselves, with no inner call, and
ISteamRemoteStorage's oldest take fewer arguments, so those slots take their names from
UGC_SLOT_NAMES and STORAGE_SLOT_NAMES, checked against the words each one pops.

Any other slot no reference version explains is named `Slot<N>` and is never served; one whose words stay
unknown gets -1 (vtable.cpp's x86 stub stops the game rather than guess).

The dump is tools/fumarole_tools/ghidra/AdapterVtables.java output; its header says how to take it.
Writes the header and prints one line per version: its slots, the unnamed ones, unknown words.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass
from pathlib import Path

from tools.fumarole_tools.flat_api import stem

HEADER = re.compile(r"^(\S+) factory \S+ vtable \S+ fields(.*)$")
SLOT_LINE = re.compile(r"^  (\d+) ([0-9a-f]+):(.*)$")
SPEC_SLOTS = re.compile(r"inline constexpr SlotSpec (\w+)Slots\[\] = \{(.*?)\};", re.S)
SPEC_ENTRY = re.compile(r'\{"(\w+)", (-?\d+), (true|false)\}')
SPEC_NAME = re.compile(r'inline constexpr InterfaceSpec (\w+)\{\s*"(\w+)",\s*"(\w+)"', re.S)
RET = re.compile(r"^RET(?: 0x([0-9a-f]+))?$")
VTABLE_LOAD = re.compile(r"^MOV (E\w\w),dword ptr \[(E\w\w)\]$")
FIELD_LOAD = re.compile(r"^MOV ECX,dword ptr \[E(?:AX|BX|CX|DX|SI|DI) \+ (0x[0-9a-f]+)\]$")
DIRECT_CALL = re.compile(r"^CALL (0x[0-9a-f]+)")
IMMEDIATE_PUSH = re.compile(r'^PUSH (0x[0-9a-f]+)(?: "([^"]*)")?$')
SAVES = {"PUSH EBP", "PUSH ESI", "PUSH EDI", "PUSH EBX"}
STACK_SUB = re.compile(r"^SUB ESP,(0x[0-9a-f]+)$")

def _slots(first: int, *names: str) -> dict[int, str]:
    return dict(enumerate(names, first))


_TEXTS = ("GetQueryUGCPreviewURL", "GetQueryUGCMetadata", "GetQueryUGCChildren",
          "GetQueryUGCStatistic", "GetQueryUGCNumAdditionalPreviews")
_PREVIEW = "GetQueryUGCAdditionalPreview"
_KEYS = "GetQueryUGCNumKeyValueTags"
_KEY = "GetQueryUGCKeyValueTag"
_FIRST_KEY = "GetQueryFirstUGCKeyValueTag"
_RELEASE = "ReleaseQueryUGCRequest"
_TAGS = ("GetQueryUGCNumTags", "GetQueryUGCTag", "GetQueryUGCTagDisplayName")
_LATER = (*_TAGS, *_TEXTS, _PREVIEW, _KEYS, _FIRST_KEY, _KEY, "GetQueryUGCContentDescriptors",
          _RELEASE)
# STEAMUGC_INTERFACE_VERSION<key>'s slots by name: the order and arguments Proton's lsteamclient
# declares per version (019, which it lacks, by its neighbours), each checked against the slot's
# words; MSVC puts the later declared overload first.
UGC_SLOT_NAMES = {
    1: _slots(13, "RequestUGCDetails"),
    2: _slots(29, "GetItemInstallInfo"),
    4: _slots(29, "GetItemState", "GetItemInstallInfo", "GetItemDownloadInfo", "DownloadItem"),
    5: _slots(5, *_TEXTS, _PREVIEW, _RELEASE),
    6: _slots(5, *_TEXTS, _PREVIEW, _RELEASE),
    8: _slots(5, *_TEXTS, _PREVIEW, _KEYS, _KEY, _RELEASE),
    11: _slots(5, *_TEXTS, _PREVIEW, _KEYS, _KEY, _RELEASE),
    12: _slots(6, *_TEXTS, _PREVIEW, _KEYS, _KEY, _RELEASE),
    13: _slots(6, *_TEXTS, _PREVIEW, _KEYS, _FIRST_KEY, _KEY, _RELEASE),
    14: _slots(6, *_TEXTS, _PREVIEW, _KEYS, _FIRST_KEY, _KEY, _RELEASE),
    18: _slots(6, *_LATER),
    19: _slots(5, "GetQueryUGCResult", *_LATER),
}
# STEAMREMOTESTORAGE_INTERFACE_VERSION<key>'s, by the same evidence.
STORAGE_SLOT_NAMES = {
    1: {4: "FileDelete"},
    3: {15: "UGCDownload", 17: "UGCRead"},
    4: {17: "UGCDownload", 19: "UGCRead"},
    5: {17: "UGCDownload", 19: "UGCRead", 22: "PublishFile", 23: "PublishWorkshopFile",
        24: "UpdatePublishedFile", 25: "GetPublishedFileDetails"},
    6: {17: "UGCDownload", 20: "UGCRead", 32: "GetPublishedFileDetails", 43: "PublishVideo"},
    7: {17: "UGCDownload", 20: "UGCRead", 32: "GetPublishedFileDetails"},
    8: {21: "UGCDownload", 24: "UGCRead", 36: "GetPublishedFileDetails"},
    9: {21: "UGCDownload", 24: "UGCRead", 36: "GetPublishedFileDetails"},
    10: {24: "UGCRead", 36: "GetPublishedFileDetails"},
    11: {24: "UGCRead"},
}
SLOT_WORDS = {
    "FileDelete": {1}, "UGCDownload": {2}, "UGCRead": {4, 5}, "PublishFile": {7},
    "PublishWorkshopFile": {6}, "UpdatePublishedFile": {10}, "GetPublishedFileDetails": {2},
    "PublishVideo": {7},
    "GetQueryUGCResult": {4}, "GetQueryUGCNumTags": {3}, "GetQueryUGCTag": {6},
    "GetQueryUGCTagDisplayName": {6}, "GetQueryUGCPreviewURL": {5}, "GetQueryUGCMetadata": {5},
    "GetQueryUGCChildren": {5}, "GetQueryUGCStatistic": {5},
    "GetQueryUGCNumAdditionalPreviews": {3}, _PREVIEW: {6, 9}, _KEYS: {3}, _KEY: {8},
    _FIRST_KEY: {6}, "GetQueryUGCContentDescriptors": {5}, _RELEASE: {2},
    "RequestUGCDetails": {2}, "GetItemState": {2}, "GetItemInstallInfo": {5, 6},
    "GetItemDownloadInfo": {4}, "DownloadItem": {3},
}


def slot_name(version: str, index: int, words: int | None) -> str | None:
    """The name given by hand to a slot no reference names; refused when its words disagree."""
    if version.startswith("STEAMUGC_"):
        names = UGC_SLOT_NAMES
    elif version.startswith("STEAMREMOTESTORAGE_"):
        names = STORAGE_SLOT_NAMES
    else:
        return None
    name = names.get(number(version), {}).get(index)
    if name is not None and words not in SLOT_WORDS[name]:
        raise SystemExit(f"{version} slot {index} pops {words} words, {name} does not")
    return name


STRUCT_RETURN_TAIL = ["MOV EAX,dword ptr [EBP + 0x8]", "POP EBP"]


@dataclass
class AdapterSlot:
    function: str
    key: tuple | None
    words: int | None  # None: the slot tail jumps, so its own code does not show the words
    tail: bool
    returns_struct: bool
    inner_words: int | None  # words the slot pushes for the inner method it calls


@dataclass
class Reference:
    family: str
    version: str
    slots: list[tuple[str, int, bool]]


def pushed_words(instructions: list[str]) -> int:
    """Stack words pushed for a call: argument pushes, not callee-saved register saves, plus a
    struct copied onto the stack through `sub esp,N` and a register set from ESP."""
    words = 0
    for i, text in enumerate(instructions):
        if text.startswith("CALL"):
            words = 0  # those pushes were an earlier call's arguments
        elif text == "PUSH ECX" and i > 0 and instructions[i - 1] == "MOV EBP,ESP":
            continue  # room for a local
        elif text.startswith("PUSH ") and text not in SAVES:
            words += 1
        elif (sub := STACK_SUB.match(text)) and any(
            t.startswith("MOV ") and t.endswith(",ESP") for t in instructions[i + 1 :]
        ):
            words += int(sub.group(1), 16) // 4
    return words


def call_index(instructions: list[str], load: int) -> int | None:
    """The call that uses the method pointer read at `load`: that instruction, or a later
    `call reg` of the register it loaded."""
    if instructions[load].startswith("CALL"):
        return load
    if target := re.match(r"^MOV (E\w\w),dword ptr", instructions[load]):
        for k in range(load + 1, len(instructions)):
            if instructions[k] == f"CALL {target.group(1)}":
                return k
    return None


def analyse(body: str, fields: dict[str, str], family: str) -> AdapterSlot:
    """The slot's inner method key and words. A field the factory's decompile does not map to an
    engine getter keys by its offset within the family, whose adapters share a layout."""
    instructions = [part.strip() for part in body.split("|") if part.strip()]
    last = instructions[-1] if instructions else ""
    words = None
    if match := RET.match(last):
        words = int(match.group(1) or "0", 16) // 4
    tail = last.startswith("JMP") and not last.startswith("JMP 0x")
    returns_struct = words is not None and instructions[-3:-1] == STRUCT_RETURN_TAIL
    if not any(VTABLE_LOAD.match(text) for text in instructions):
        # ISteamClient's interface getters: a helper called with the family name (or 0).
        for i, text in enumerate(instructions):
            if match := IMMEDIATE_PUSH.match(text):
                helper = next(
                    (
                        DIRECT_CALL.match(t).group(1)
                        for t in instructions[i:]
                        if DIRECT_CALL.match(t)
                    ),
                    None,
                )
                if helper:
                    key = ("helper", match.group(2) or match.group(1), helper)
                    return AdapterSlot("", key, words, tail, returns_struct, None)
        return AdapterSlot("", None, words, tail, returns_struct, None)
    for i, text in enumerate(instructions):
        if match := VTABLE_LOAD.match(text):
            vtable = re.escape(match.group(1))
            source = None
            for earlier in reversed(instructions[:i]):
                if field := FIELD_LOAD.match(earlier):
                    getter = fields.get(str(int(field.group(1), 16)))
                    source = f"getter {getter}" if getter else f"{family} field {field.group(1)}"
                    break
                if call := DIRECT_CALL.match(earlier):
                    source = "call " + call.group(1)
                    break
            through = re.compile(rf"dword ptr \[{vtable}(?: \+ (0x[0-9a-f]+))?\]")
            for j in range(i + 1, len(instructions)):
                if found := through.search(instructions[j]):
                    if source is None:
                        break
                    key = ("inner", source, found.group(1) or "0x0")
                    inner = None
                    if words is not None:
                        end = call_index(instructions, j)
                        inner = None if end is None else pushed_words(instructions[:end])
                    return AdapterSlot("", key, words, tail, returns_struct, inner)
            break
    return AdapterSlot("", None, words, tail, returns_struct, None)


def read_dumps(paths: list[Path]) -> dict[str, list[AdapterSlot]]:
    adapters: dict[str, list[AdapterSlot]] = {}
    current: list[AdapterSlot] | None = None
    fields: dict[str, str] = {}
    for path in paths:
        for line in path.read_text().splitlines():
            if header := HEADER.match(line):
                version = header.group(1)
                fields = dict(pair.split("=") for pair in header.group(2).split())
                current = None if version in adapters else adapters.setdefault(version, [])
            elif (slot := SLOT_LINE.match(line)) and current is not None:
                adapter_slot = analyse(slot.group(3), fields, stem(version))
                adapter_slot.function = slot.group(2)
                current.append(adapter_slot)
    return adapters


def read_references(specs: Path) -> dict[str, Reference]:
    text = specs.read_text()
    slots = {
        name: [(m, int(w), r == "true") for m, w, r in SPEC_ENTRY.findall(body)]
        for name, body in SPEC_SLOTS.findall(text)
    }
    return {
        version: Reference(family, version, slots[ident])
        for ident, family, version in SPEC_NAME.findall(text)
        if ident in slots
    }


def number(version: str) -> int:
    return int(re.search(r"\d*$", version).group() or "0")


def family_of(version: str, references: list[Reference]) -> str:
    if references:
        return references[0].family
    return "I" + re.sub(r"\d+$", "", version)


def observed_inner_words(
    adapters: dict[str, list[AdapterSlot]], references: dict[str, Reference]
) -> dict[tuple, set[int]]:
    """Each inner method's stack words: what adapters push to call it, and the flat-verified words
    of reference slots that tail jump to it."""
    observed: dict[tuple, set[int]] = {}
    for version, slots in adapters.items():
        ref = references.get(version)
        for index, slot in enumerate(slots):
            if slot.key is None or slot.key[0] != "inner":
                continue
            if slot.inner_words is not None:
                observed.setdefault(slot.key, set()).add(slot.inner_words)
            elif slot.tail and ref and index < len(ref.slots) and ref.slots[index][1] >= 0:
                observed.setdefault(slot.key, set()).add(ref.slots[index][1])
    return observed


def with_words(slot: AdapterSlot, inner_words: dict[tuple, set[int]]) -> AdapterSlot:
    """A tail-jumping slot passes its caller's words on unchanged: the inner method's words."""
    known = inner_words.get(slot.key, set())
    if not slot.tail or len(known) != 1:
        return slot
    return AdapterSlot(
        slot.function, slot.key, next(iter(known)), slot.tail, slot.returns_struct, slot.inner_words
    )


Slots = list[tuple[str, int, bool]]


def derive(
    version: str,
    adapters: dict[str, list[AdapterSlot]],
    references: dict[str, Reference],
    inner_words: dict[tuple, set[int]],
) -> tuple[str, Slots, list[int]]:
    """The version's family, its slots, and the slot numbers no reference explains."""
    refs = sorted(
        (
            r
            for v, r in references.items()
            if stem(v) == stem(version)
            and v != version
            and v in adapters
            and len(adapters[v]) >= len(r.slots)
        ),
        key=lambda r: number(r.version),
        reverse=True,
    )
    result = []
    unnamed = []
    for index, adapter_slot in enumerate(adapters[version]):
        slot = with_words(adapter_slot, inner_words)
        named = None
        for ref in refs:
            for ref_slot, spec in zip(adapters[ref.version], ref.slots, strict=False):
                if slot.key and ref_slot.function == slot.function:
                    named = (spec[0], spec[1] if spec[1] >= 0 else slot.words, spec[2])
                    break
            if named:
                break
        for ref in refs if named is None and slot.key else []:
            for ref_slot, spec in zip(adapters[ref.version], ref.slots, strict=False):
                if ref_slot.key != slot.key:
                    continue
                words = slot.words
                if spec[1] < 0 and not slot.tail:
                    continue  # an adapter that reshapes the call needs a reference with words
                if words is not None and spec[1] >= 0 and words != spec[1]:
                    continue
                named = (spec[0], words, spec[2])
                break
            if named:
                break
        if named is None:
            name = slot_name(version, index, slot.words)
            if name is None:
                unnamed.append(index)
            named = (name or f"Slot{index}", slot.words, slot.returns_struct)
        name, words, returns_struct = named
        result.append((name, -1 if words is None else words, returns_struct))
    return family_of(version, refs), result, unnamed


def identifier(family: str, version: str) -> str:
    return f"k{family[1:]}{number(version):03d}"


def emit(tables: list[tuple[str, str, list[tuple[str, int, bool]]]]) -> str:
    out = [
        "#pragma once",
        "",
        "// Generated by tools/fumarole_tools/adapter_specs.py from the adapter vtables of",
        "// Valve's 32-bit steamclient.dll (Steamworks SDK Redist), named by the versions",
        "// interface_specs.h holds. Do not edit; regenerate from an AdapterVtables.java dump.",
        "",
        '#include "steamclient/interface_spec.h"',
        "",
        "namespace fumarole::steamclient::specs {",
        "",
    ]
    names = []
    for family, version, slots in tables:
        ident = identifier(family, version)
        names.append(ident)
        out.append(f"inline constexpr SlotSpec {ident}Slots[] = {{")
        for method, words, returns_struct in slots:
            out.append(f'    {{"{method}", {words}, {"true" if returns_struct else "false"}}},')
        out.append("};")
        out.append(
            f'inline constexpr InterfaceSpec {ident}{{"{family}", "{version}", {ident}Slots}};'
        )
        out.append("")
    out.append("inline constexpr const InterfaceSpec* kLegacy[] = {")
    out.extend(f"    &{ident}," for ident in names)
    out.append("};")
    out.append("")
    out.append("} // namespace fumarole::steamclient::specs")
    out.append("")
    return "\n".join(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("out", type=Path, help="header to write (legacy_sdk_specs.h)")
    parser.add_argument(
        "--dump",
        type=Path,
        action="append",
        required=True,
        help="AdapterVtables.java output (repeatable)",
    )
    parser.add_argument(
        "--specs", type=Path, required=True, help="interface_specs.h, whose versions name the slots"
    )
    parser.add_argument(
        "versions", nargs="*", help="versions to write (default: the ones the header holds)"
    )
    args = parser.parse_args()
    adapters = read_dumps(args.dump)
    references = read_references(args.specs)
    versions = args.versions or list(read_references(args.out))
    inner_words = observed_inner_words(adapters, references)
    tables = []
    for version in versions:
        if version not in adapters:
            print(f"{version}: not in the dump", file=sys.stderr)
            return 1
        family, slots, unnamed = derive(version, adapters, references, inner_words)
        tables.append((family, version, slots))
        unknown = sum(1 for s in slots if s[1] < 0)
        print(
            f"{version}: {len(slots)} slots, unnamed {unnamed or 'none'}, unknown words {unknown}"
        )
    tables.sort(key=lambda t: (t[0], number(t[1])))
    args.out.write_text(emit(tables))
    return 0


if __name__ == "__main__":
    sys.exit(main())
