"""Stage Oscar64 const data under Atari OS ROM before the original RUNAD.

The video arena serves as scratch space. Each INIT routine restores the OS
ROM before returning to the loader.
"""

import hashlib
import re
import struct
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

STAGE, LOADER, ARENA_END = 0x4000, 0x5F00, 0x6000
CAPACITY = LOADER - STAGE


def require(condition, message):
    if not condition:
        raise ValueError(message)


def segment(address, payload):
    require(payload and 0 <= address < address + len(payload) <= 65536, "invalid output segment")
    return struct.pack("<HH", address, address + len(payload) - 1) + payload


def read_xex(blob):
    require(blob[:2] == b"\xff\xff", "missing XEX header")
    memory, written = bytearray(65536), bytearray(65536)
    cursor = 2
    while cursor < len(blob):
        require(cursor + 2 <= len(blob), "truncated segment start")
        low = int.from_bytes(blob[cursor : cursor + 2], "little")
        cursor += 2
        if low == 65535:
            continue
        require(cursor + 2 <= len(blob), "truncated segment end")
        high = int.from_bytes(blob[cursor : cursor + 2], "little")
        cursor += 2
        require(low <= high, "reversed input segment")
        count = high - low + 1
        require(cursor + count <= len(blob), "truncated segment payload")
        require(not any(written[low : high + 1]), "overlapping input segments")
        memory[low : high + 1] = blob[cursor : cursor + count]
        written[low : high + 1] = b"\1" * count
        cursor += count
    require(written[0x2E0:0x2E2] == b"\1\1", "missing complete RUNAD")
    require(not any(written[0x2E2:0x2E4]), "original INITAD is unsupported")
    return memory, written


@dataclass(frozen=True)
class Object:
    low: int
    high: int
    name: str
    kind: str


def bss_sections(text):
    require(text.startswith("sections\n") and "\nregions\n" in text, "incomplete map sections")
    result = {}
    for line in text.split("\nregions\n", 1)[0].removeprefix("sections\n").splitlines():
        if not line.strip():
            continue
        match = re.fullmatch(r"([0-9a-fA-F]+) - ([0-9a-fA-F]+) : (\w+), (\S+)", line)
        require(match is not None, "malformed map section: " + line)
        low, high, flag, name = match.groups()
        low, high = int(low, 16), int(high, 16)
        require(0 <= low <= high <= 65536, "section outside 64KB")
        if flag == "BSS":
            result.setdefault(name, []).append((low, high))
    return result


def read_map(text, labels, listing=None, memory=None):
    require(text.endswith("\n") and labels.endswith("\n"), "incomplete map/labels final line")
    require("\nobjects\n" in text and "\nobjects by size\n" in text, "incomplete map object table")
    body = text.split("\nobjects\n", 1)[1].split("\nobjects by size\n", 1)[0]
    objects = []
    for line in body.splitlines():
        if not line.strip():
            continue
        match = re.fullmatch(r"([0-9a-fA-F]+) - ([0-9a-fA-F]+) : ([^,]+), (\S+)", line)
        require(match is not None, "malformed map object: " + line)
        lo, hi, name, kind = match.groups()
        lo, hi = int(lo, 16), int(hi, 16)
        require(0 <= lo <= hi <= 65536, "object outside 64KB: " + name)
        objects.append(Object(lo, hi, name, kind))
    require(objects, "empty map")
    # The compiler emits an independent size index. Labels contain starts only,
    # so they cannot catch a truncated all-zero constant's final byte.
    size_objects = []
    for line in text.split("\nobjects by size\n", 1)[1].splitlines():
        if not line.strip():
            continue
        match = re.fullmatch(r"([0-9a-fA-F]+) \(([0-9a-fA-F]+)\) : ([^,]+), (\S+)", line)
        require(match is not None, "malformed map size index: " + line)
        lo, size, name, kind = match.groups()
        lo, size = int(lo, 16), int(size, 16)
        require(lo + size <= 65536, "size index outside 64KB")
        size_objects.append(Object(lo, lo + size, name, kind))
    # Pinned Oscar omits anonymous DATA:code literal blocks from the size index.
    # Validate named entries against that index and anonymous bytes against the
    # independent assembler listing instead of exempting their size/content.
    require(
        Counter(o for o in objects if o.name != "*") == Counter(size_objects),
        "map object/size index mismatch",
    )
    anonymous = [o for o in objects if o.name == "*"]
    if anonymous:
        require(
            listing is not None and listing.endswith("\n"),
            "anonymous objects require complete compiler listing",
        )
        byte_blocks = {}
        for block in re.split(r"^-+\n", listing, flags=re.MULTILINE):
            rows = []
            for line in block.splitlines():
                match = re.fullmatch(r"([0-9a-fA-F]+) : __ __ __ BYT ([0-9a-fA-F ]+) : .*", line)
                if match:
                    values = match[2].split()
                    require(all(len(v) == 2 for v in values), "malformed listing byte block")
                    rows.append((int(match[1], 16), bytes(int(v, 16) for v in values)))
            if not rows:
                continue
            start, payload = rows[0][0], bytearray()
            for address, values in rows:
                require(address == start + len(payload), "noncontiguous listing byte block")
                payload.extend(values)
            require(start not in byte_blocks, "duplicate listing byte block")
            byte_blocks[start] = bytes(payload)
        for obj in anonymous:
            require(
                obj.kind == "DATA:code" and obj.low < obj.high <= 0xC000,
                "unsupported anonymous object kind/range",
            )
            payload = byte_blocks.get(obj.low)
            require(
                payload is not None and len(payload) == obj.high - obj.low,
                "anonymous object/listing size mismatch",
            )
            require(
                memory is not None and memory[obj.low : obj.high] == payload,
                "anonymous object/listing bytes mismatch",
            )
    pairs = {(o.low, o.name) for o in objects}
    # Oscar escapes private symbol punctuation (e.g. @ as ?40) in VICE labels.
    label_pairs = {
        (int(a, 16), re.sub(r"\?([0-9a-fA-F]{2})", lambda m: chr(int(m[1], 16)), n))
        for a, n in re.findall(r"^al\s+([0-9a-fA-F]+)\s+\.(\S+)\s*$", labels, re.MULTILINE)
    }
    require(label_pairs, "missing compiler labels")
    require(label_pairs <= pairs, "map is missing a compiler label object")
    require(
        {p for p in pairs if p[1] != "*"} <= label_pairs,
        "map object does not match compiler labels",
    )
    return objects


class Code:
    def __init__(self):
        self.data = bytearray()
        self.labels, self.branches = {}, []

    def put(self, *values):
        self.data.extend(values)

    def mark(self, label):
        self.labels[label] = len(self.data)

    def branch(self, opcode, label):
        self.put(opcode, 0)
        self.branches.append((len(self.data) - 1, label))

    def finish(self):
        for position, label in self.branches:
            delta = self.labels[label] - (position + 1)
            require(-128 <= delta <= 127, "bootstrap branch overflow")
            self.data[position] = delta & 255
        require(len(self.data) <= ARENA_END - LOADER, "bootstrap exceeds scratch")
        return bytes(self.data)


def prologue(c):
    # Save P/A/X/Y before changing IRQ and NMI policy. No zero-page storage.
    c.put(0x08, 0x78, 0x48, 0x8A, 0x48, 0x98, 0x48, 0xA9, 0, 0x8D, 0x0E, 0xD4, 0xEA, 0xEA)


def epilogue(c):
    # OS startup NMI mask is VBI only; ROM is on before re-enabling it.
    c.put(0xA9, 0x40, 0x8D, 0x0E, 0xD4, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x28, 0x60)


def boot_prefix():
    c = Code()
    prologue(c)
    c.put(0xAD, 1, 0xD3, 0x09, 0x83, 0x8D, 1, 0xD3)
    epilogue(c)
    return c.finish()


def copy_code(destination, count):
    require(1 <= count <= CAPACITY, "invalid copy length")
    require(
        (0xC000 <= destination < destination + count <= 0xD000)
        or (0xD800 <= destination < destination + count <= 0xFFFA),
        "copy destination crosses ROM/I/O/vector boundary",
    )
    c = Code()
    prologue(c)
    c.put(0xAD, 1, 0xD3, 0x48, 0x29, 0xFE, 0x8D, 1, 0xD3)
    whole, tail = divmod(count, 256)
    if whole:
        c.put(0xA0, whole, 0xA2, 0)
        c.mark("page")
        c.mark("source")
        c.put(0xBD, STAGE & 255, STAGE >> 8)
        c.mark("destination")
        c.put(0x9D, destination & 255, destination >> 8, 0xE8)
        c.branch(0xD0, "page")
        # Modify absolute operand high bytes only in this transient loader.
        for label in ("source", "destination"):
            address = LOADER + c.labels[label] + 2
            c.put(0xEE, address & 255, address >> 8)
        c.put(0x88)
        c.branch(0xD0, "page")
    if tail:
        c.put(0xA2, 0)
        c.mark("tail")
        source = STAGE + whole * 256
        target = destination + whole * 256
        c.put(0xBD, source & 255, source >> 8, 0x9D, target & 255, target >> 8, 0xE8, 0xE0, tail)
        c.branch(0xD0, "tail")
    c.put(0x68, 0x8D, 1, 0xD3)
    epilogue(c)
    return c.finish()


def intervals(addresses):
    result = []
    for address in sorted(addresses):
        if result and result[-1][1] == address:
            result[-1][1] += 1
        else:
            result.append([address, address + 1])
    return result


def convert(blob, map_text, labels, arena_name, listing=None, deferred_bss=()):
    memory, written = read_xex(blob)
    objects = read_map(map_text, labels, listing, memory)
    uninitialized = bss_sections(map_text)
    deferred_bss = tuple(deferred_bss)
    require(len(set(deferred_bss)) == len(deferred_bss), "duplicate deferred BSS section")
    screen_sections = []
    for name in deferred_bss:
        require(
            name not in ("bss", "stack", "heap", "zeropage", "code", "data", "startup"),
            "reserved deferred BSS section: " + name,
        )
        spans = uninitialized.get(name, ())
        screen = spans == [(0xBC00, 0xC000)]
        require(
            spans and (screen or all(0x0800 <= a < b <= 0x2000 for a, b in spans)),
            "deferred BSS section outside DOS pool or not BSS: " + name,
        )
        if screen:
            screen_sections.append(name)
        require(
            any(o.kind == "DATA:" + name and o.low < o.high for o in objects),
            "unused deferred BSS section: " + name,
        )
    require(len(screen_sections) <= 1, "multiple old-screen BSS sections")
    if screen_sections:
        header = map_text.split("\nregions\n", 1)[0]
        for low, high, flag in re.findall(
            r"^([0-9a-fA-F]+) - ([0-9a-fA-F]+) : (STACK|SSTACK|HEAP),", header, re.MULTILINE
        ):
            low, high = int(low, 16), int(high, 16)
            require(
                not (low < high and low < 0xC000 and high > 0xBC00),
                flag + " overlaps old-screen pool",
            )
    if deferred_bss:
        bounds = {
            name: [o.low for o in objects if o.name == name] for name in ("BSSStart", "BSSEnd")
        }
        require(
            all(len(values) == 1 for values in bounds.values()),
            "deferred BSS requires exact CRT BSS bounds",
        )
        crt_start, crt_end = bounds["BSSStart"][0], bounds["BSSEnd"][0]
        require(
            crt_start <= crt_end and not (crt_start < 0x2000 and crt_end > 0x0800),
            "CRT BSS clear overlaps DOS pool",
        )
        require(
            not screen_sections or not (crt_start < 0xC000 and crt_end > 0xBC00),
            "CRT BSS clear overlaps old-screen pool",
        )

    def is_bss(obj):
        return any(
            a <= obj.low <= obj.high <= b
            for a, b in uninitialized.get(obj.kind.partition(":")[2], ())
        )

    arenas = [o for o in objects if o.name == arena_name]
    require(
        len(arenas) == 1
        and (arenas[0].low, arenas[0].high) == (STAGE, ARENA_END)
        and arenas[0].kind.startswith("DATA:")
        and is_bss(arenas[0]),
        "missing exact uninitialized future video arena",
    )
    claimed, low, high = set(), set(), set()
    omitted_bss, deferred_objects = [], []
    for o in objects:
        if o.low == o.high or not o.kind.startswith(("DATA:", "NATIVE_CODE:")):
            continue
        if o.kind == "DATA:zeropage":
            continue
        require(not any(a in claimed for a in range(o.low, o.high)), "overlapping mapped objects")
        claimed.update(range(o.low, o.high))
        if o == arenas[0]:
            continue
        if o.kind.partition(":")[2] in deferred_bss:
            lower, upper = (
                (0xBC00, 0xC000)
                if o.kind.partition(":")[2] in screen_sections
                else (0x0800, 0x2000)
            )
            require(
                o.kind.startswith("DATA:") and is_bss(o) and lower <= o.low < o.high <= upper,
                "invalid deferred BSS object: " + o.name,
            )
            require(
                all(not written[a] or memory[a] == 0 for a in range(o.low, o.high)),
                "deferred BSS contains initialized bytes: " + o.name,
            )
            deferred_objects.append({"name": o.name, "range": [o.low, o.high], "kind": o.kind})
            continue
        is_low = (0x2000 <= o.low < o.high <= STAGE) or (ARENA_END <= o.low < o.high <= 0xBC00)
        is_high = (0xC000 <= o.low < o.high <= 0xD000) or (0xD800 <= o.low < o.high <= 0xFFFA)
        require(is_low or is_high, "mapped object in forbidden area: " + o.name)
        require(not (is_high and o.kind.startswith("NATIVE_CODE:")), "executable code under ROM")
        available = written[o.low : o.high]
        if not all(available) and is_bss(o):
            # Custom BSS may lie outside Oscar's initialized load chunks or
            # partly in their zero alignment gaps. Never discard real data.
            require(
                all(not written[a] or memory[a] == 0 for a in range(o.low, o.high)),
                "partly written BSS contains initialized bytes: " + o.name,
            )
            omitted_bss.append({"name": o.name, "range": [o.low, o.high], "kind": o.kind})
            continue
        require(all(available), "mapped object missing source bytes: " + o.name)
        (low if is_low else high).update(range(o.low, o.high))
    # Alignment holes are zero-filled by Oscar. Do not silently drop unknown data.
    require(
        all(
            not value or address in claimed or address in (0x2E0, 0x2E1)
            for address, value in enumerate(memory)
        ),
        "unmapped nonzero source bytes",
    )
    run = int.from_bytes(memory[0x2E0:0x2E2], "little")
    require(
        any(o.kind.startswith("NATIVE_CODE:") and o.low <= run < o.high for o in objects),
        "RUNAD is not mapped executable code",
    )
    output = bytearray(b"\xff\xff")

    def init(code):
        output.extend(segment(LOADER, code))
        output.extend(segment(0x2E2, struct.pack("<H", LOADER)))

    init(boot_prefix())
    low_ranges = intervals(low)
    for start, end in low_ranges:
        output.extend(segment(start, memory[start:end]))
    copies = []
    for start, end in intervals(high):
        for address in range(start, end, CAPACITY):
            stop = min(address + CAPACITY, end)
            output.extend(segment(STAGE, memory[address:stop]))
            code = copy_code(address, stop - address)
            init(code)
            copies.append({"destination": address, "length": stop - address, "loader": len(code)})
    output.extend(segment(0x2E0, struct.pack("<H", run)))
    report = {
        "input_sha256": hashlib.sha256(blob).hexdigest(),
        "map_sha256": hashlib.sha256(map_text.encode()).hexdigest(),
        "labels_sha256": hashlib.sha256(labels.encode()).hexdigest(),
        "listing_sha256": hashlib.sha256(listing.encode()).hexdigest()
        if listing is not None
        else None,
        "output_sha256": hashlib.sha256(output).hexdigest(),
        "run": run,
        "arena": [STAGE, ARENA_END],
        "transient_loader_capacity": 256,
        "permanent_loader_bytes": 0,
        "low_ranges": low_ranges,
        "copies": copies,
        "omitted_bss": omitted_bss,
        "bytes": len(output),
    }
    if deferred_bss:
        report["deferred_bss"] = {
            "sections": list(deferred_bss),
            "objects": deferred_objects,
            "pool": [0x0800, 0x2000],
            "crt_bss": [crt_start, crt_end],
            "explicit_init_after_takeover": True,
        }
        if screen_sections:
            report["deferred_bss"]["screen_sections"] = screen_sections
            report["deferred_bss"]["screen_pool"] = [0xBC00, 0xC000]
    return bytes(output), report


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
NATIVE = BUILD / "native.xex"
PROGRAM = BUILD / "Raid-on-Fort-Knox-Deluxe.xex"
PLAYER = ROOT / "release" / "raid-on-fort-knox-atari-deluxe-1.0.zip"
DEFERRED = ("vhud", "vwork", "dxvideo_buffers", "dx_main_state", "dx_pm_back")


def symbols(native=NATIVE):
    text = native.with_suffix(".lbl").read_text()
    return {
        name: int(addr, 16)
        for addr, name in re.findall(r"^al\s+([0-9a-fA-F]+)\s+\.(\S+)", text, re.MULTILINE)
    }


def stage(native=NATIVE):
    """Check all memory reservations before generating the INIT records."""
    text = native.with_suffix(".map").read_text()
    labels = native.with_suffix(".lbl").read_text()
    listing = native.with_suffix(".asm").read_text()
    data = native.read_bytes()
    sections = bss_sections(text)
    require(
        sections.get("dx_pm_back") == [(0x1B00, 0x2000)] and "psq_state" not in sections,
        "Bad sprite buffer placement",
    )
    memory, _ = read_xex(data)
    objects = read_map(text, labels, listing, memory)
    sizes = {o.name: o.high - o.low for o in objects}
    for name, size in (("pm", 25), ("pf", 20), ("pl", 49)):
        require(sizes.get(name) == size, f"Unexpected layout for {name}")
    game, _ = convert(data, text, labels, "dx_main_arena", listing, deferred_bss=DEFERRED)
    return game


def verify(native=NATIVE, staged=PROGRAM):
    require(staged.read_bytes() == stage(native), "XEX and compiler output differ")


if __name__ == "__main__":
    PROGRAM.write_bytes(stage())
