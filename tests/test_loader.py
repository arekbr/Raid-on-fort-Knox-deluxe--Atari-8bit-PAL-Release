"""Exercise the INIT copier, memory limits and damaged input files."""

import re
import unittest
from hashlib import sha256

import xex as rom
from machine import Bus, init, records


def fixture():
    objects = [
        (0x2000, b"\xa9\x17\x60", "startup", "NATIVE_CODE:startup"),
        (0xA000, b"BASIC must be off", "low_data", "DATA:data"),
        (0xC000, bytes((n * 17 + 3) & 255 for n in range(4096)), "ro_c", "DATA:rom_c"),
        (0xD800, bytes((n * 31 + 7) & 255 for n in range(10234)), "ro_d", "DATA:rom_d"),
    ]
    # Simulate Oscar's flat load image, including zero holes through I/O.
    memory = bytearray(0x10000)
    entries = []
    for start, data, name, kind in objects:
        memory[start : start + len(data)] = data
        entries.append(f"{start:04x} - {start + len(data):04x} : {name}, {kind}")
    entries.append("4000 - 6000 : videoarena, DATA:video")
    sizes = []
    for entry in entries:
        start, end, name, kind = re.fullmatch(r"(\w+) - (\w+) : ([^,]+), (\S+)", entry).groups()
        sizes.append(f"{start} ({int(end, 16) - int(start, 16):04x}) : {name}, {kind}")
    text = (
        "sections\n4000 - 6000 : BSS, video\n\nregions\n\nobjects\n"
        + "\n".join(entries)
        + "\n\nobjects by size\n"
        + "\n".join(sizes)
        + "\n"
    )
    labels = (
        "\n".join("al " + line[:4] + " ." + line.split(" : ")[1].split(",")[0] for line in entries)
        + "\n"
    )
    blob = (
        b"\xff\xff" + rom.segment(0x2000, memory[0x2000:0xFFFA]) + rom.segment(0x2E0, b"\x00\x20")
    )
    return blob, text, labels, objects


class CopyTests(unittest.TestCase):
    def test_deferred_dos_bss_is_explicit_and_never_loaded(self):
        blob, mapping, labels, _ = fixture()
        mapping = mapping.replace("sections\n", "sections\n0800 - 2000 : BSS, borrowed\n")
        mapping = mapping.replace(
            "\nobjects by size\n",
            "\n0800 - 2000 : pool, DATA:borrowed\n"
            "3100 - 3100 : BSSStart, START:bss\n"
            "3200 - 3200 : BSSEnd, END:bss\n\nobjects by size\n",
        )
        mapping += (
            "0800 (1800) : pool, DATA:borrowed\n"
            "3100 (0000) : BSSStart, START:bss\n"
            "3200 (0000) : BSSEnd, END:bss\n"
        )
        labels += "al 0800 .pool\nal 3100 .BSSStart\nal 3200 .BSSEnd\n"
        with self.assertRaisesRegex(ValueError, "forbidden area"):
            rom.convert(blob, mapping, labels, "videoarena")
        output, report = rom.convert(blob, mapping, labels, "videoarena", deferred_bss=["borrowed"])
        self.assertEqual(report["deferred_bss"]["crt_bss"], [0x3100, 0x3200])
        self.assertEqual(
            report["deferred_bss"]["objects"],
            [{"name": "pool", "range": [0x0800, 0x2000], "kind": "DATA:borrowed"}],
        )
        for lo, payload in records(output):
            self.assertFalse(lo < 0x2000 and lo + len(payload) > 0x0800)
        for variant in (blob, blob + rom.segment(0x0800, bytes(6144))):
            self.assertEqual(
                rom.convert(variant, mapping, labels, "videoarena", deferred_bss=["borrowed"])[0],
                output,
            )
        bad = [
            (blob, mapping, ["borrowed", "borrowed"], "duplicate"),
            (blob, mapping, ["bss"], "reserved"),
            (blob, mapping, ["missing"], "not BSS"),
            (blob, mapping.replace("BSS, borrowed", "DATA, borrowed"), ["borrowed"], "not BSS"),
            (
                blob,
                mapping.replace("0800 - 2000 : BSS", "0700 - 2000 : BSS"),
                ["borrowed"],
                "outside DOS",
            ),
            (
                blob,
                mapping.replace("0800 - 2000 : BSS", "0800 - 2001 : BSS"),
                ["borrowed"],
                "outside DOS",
            ),
            (blob + rom.segment(0x0800, b"\x01"), mapping, ["borrowed"], "initialized bytes"),
            (
                blob,
                mapping.replace("3100 - 3100", "1000 - 1000").replace("3100 (0000)", "1000 (0000)"),
                ["borrowed"],
                "compiler label",
            ),
        ]
        for image, text, names, reason in bad:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                rom.convert(image, text, labels, "videoarena", deferred_bss=names)
        # Mutate independent map and labels together: CRT could erase DOS before main.
        for text, symbols in [
            (
                mapping.replace("3100 - 3100", "1000 - 1000").replace("3100 (0000)", "1000 (0000)"),
                labels.replace("al 3100", "al 1000"),
            ),
            (
                mapping.replace("3200 - 3200", "3000 - 3000").replace("3200 (0000)", "3000 (0000)"),
                labels.replace("al 3200", "al 3000"),
            ),
        ]:
            with self.assertRaisesRegex(ValueError, "CRT BSS clear"):
                rom.convert(blob, text, symbols, "videoarena", deferred_bss=["borrowed"])

    def test_copy_boundaries_and_cpu(self):
        for target, count in [
            (0xC000, 1),
            (0xC07F, 255),
            (0xC080, 256),
            (0xC001, 257),
            (0xC000, 4096),
            (0xD800, 7936),
            (0xF700, 0x8FA),
        ]:
            for flags in (0, 4, 8, 12):
                with self.subTest(target=target, count=count, flags=flags):
                    bus = Bus(0xFF)
                    payload = bytes((i * 37 + (i >> 8) * 13 + 1) & 255 for i in range(count))
                    bus.ram[0x4000 : 0x4000 + count] = payload
                    code = rom.copy_code(target, count)
                    bus.ram[0x5F00 : 0x5F00 + len(code)] = code
                    before = bus.ram[:]
                    init(bus, flags)
                    self.assertEqual(bus.ram[target : target + count], payload)
                    self.assertEqual(bus.pb, 0xFF)
                    for lo, hi in [
                        (0, 0x100),
                        (0x200, 0x4000),
                        (0x6000, target),
                        (target + count, 0x10000),
                    ]:
                        self.assertEqual(bus.ram[lo:hi], before[lo:hi])
                    self.assertTrue(all(a in (0xD301, 0xD40E) for a, v in bus.hardware_writes))

    def test_complete_image_and_basic(self):
        original, text, labels, objects = fixture()
        output, report = rom.convert(original, text, labels, "videoarena")
        self.assertEqual(report["bytes"], len(output))
        self.assertEqual(report["output_sha256"], sha256(output).hexdigest())
        for initial_pb in (0xFD, 0xFF, 0xBD):
            bus = Bus(initial_pb)
            before = bus.ram[:]
            for start, payload in records(output):
                self.assertFalse(start < 0xD800 and start + len(payload) > 0xD000)
                self.assertFalse(start < 0x10000 and start + len(payload) > 0xFFFA)
                for offset, value in enumerate(payload):
                    bus[start + offset] = value
                if start == 0x2E2:
                    self.assertEqual(payload, b"\x00\x5f")
                    init(bus)
            for start, payload, name, kind in objects:
                self.assertEqual(bus.ram[start : start + len(payload)], payload, name)
            self.assertEqual(bus.pb, initial_pb | 0x83)
            self.assertEqual(bus.ram[0xFFFA:], before[0xFFFA:])
            self.assertEqual(bus.ram[0xBC00:0xC000], before[0xBC00:0xC000])
            self.assertEqual(bus.ram[0xD000:0xD800], before[0xD000:0xD800])
            self.assertEqual(bus.ram[0x2E0:0x2E2], b"\x00\x20")

    def test_bad_copy_is_observed(self):
        for mutant in ("bank", "source", "tail"):
            bus = Bus(0xFF)
            payload = bytes((i * 37 + 1) & 255 for i in range(257))
            bus.ram[0x4000:0x4101] = payload
            code = rom.copy_code(0xC000, len(payload))
            if mutant == "bank":
                self.assertEqual(code.count(b"\x29\xfe"), 1)
                code = code.replace(b"\x29\xfe", b"\x09\x01")
            elif mutant == "source":
                code = code.replace(b"\xbd\x00\x40", b"\xbd\x01\x40")
            else:
                code = code.replace(b"\xbd\x00\x41", b"\xbd\x01\x41")
            bus.ram[0x5F00 : 0x5F00 + len(code)] = code
            init(bus)
            self.assertNotEqual(bus.ram[0xC000:0xC101], payload, mutant)

    def test_rejected_images(self):
        blob, text, labels, _ = fixture()
        bad = [
            (blob[:-1], text, labels, "truncated"),
            (blob + rom.segment(0x2E2, b"\x00\x20"), text, labels, "INITAD"),
            (blob, text.split("objects by size")[0], labels, "incomplete map"),
            (blob, text.replace(" : ro_c,", " : renamed,"), labels, "compiler label"),
            (blob, re.sub(r"^a000 .*\n", "", text, flags=re.MULTILINE), labels, "compiler label"),
            (
                blob,
                text.replace("4000 - 6000", "4000 - 6001").replace("4000 (2000)", "4000 (2001)"),
                labels,
                "exact uninitialized future",
            ),
        ]
        for image, mapping, symbols, reason in bad:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                rom.convert(image, mapping, symbols, "videoarena")
        for target, count in [
            (0xCFFF, 2),
            (0xD000, 1),
            (0xD7FF, 2),
            (0xFFFA, 1),
            (0xFF00, 251),
            (0xD800, 7937),
        ]:
            with self.assertRaises(ValueError):
                rom.copy_code(target, count)

    def test_zero_constant_truncation_and_incomplete_size_index(self):
        blob, text, labels, _ = fixture()
        # Two real zero bytes at C000, all surrounding alignment bytes zero.
        image = bytearray(blob)
        image[6 + 0xC000 - 0x2000 : 6 + 0xD000 - 0x2000] = bytes(4096)
        text = text.replace("c000 - d000", "c000 - c002").replace("c000 (1000)", "c000 (0002)")
        _, report = rom.convert(bytes(image), text, labels, "videoarena")
        self.assertEqual(report["copies"][0]["length"], 2)
        for mapping in (
            text.replace("c000 - c002", "c000 - c001"),
            text.split("\nobjects by size\n")[0] + "\nobjects by size\n",
            text.rsplit("\n", 2)[0] + "\n",
            text[:-1],
        ):
            with (
                self.subTest(mapping=mapping[-60:]),
                self.assertRaisesRegex(ValueError, "size index|final line"),
            ):
                rom.convert(bytes(image), mapping, labels, "videoarena")

    def test_anonymous_zero_constant_requires_listing(self):
        blob, text, labels, _ = fixture()
        text = text.replace(
            "\nobjects by size\n", "\n2800 - 2802 : *, DATA:code\n\nobjects by size\n"
        )
        listing = "-----\n2800 : __ __ __ BYT 00 00 : ..\n-----\n"
        rom.convert(blob, text, labels, "videoarena", listing)
        cases = [
            (text, None, "complete compiler listing"),
            (text.replace("2800 - 2802", "2800 - 2801"), listing, "listing size"),
            (text, listing.replace("00 00", "00"), "listing size"),
            (text, listing.replace("00 00", "00 01"), "listing bytes"),
        ]
        for mapping, assembly, reason in cases:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                rom.convert(blob, mapping, labels, "videoarena", assembly)

    def test_declared_custom_bss_without_source_bytes(self):
        data = b"\xff\xff" + rom.segment(0x2000, b"\x60") + rom.segment(0x2E0, b"\x00\x20")
        mapping = (
            "sections\n3000 - 3500 : BSS, vhud\n4000 - 6000 : BSS, video\n"
            "\nregions\n\nobjects\n2000 - 2001 : start, NATIVE_CODE:code\n"
            "3000 - 3500 : hud, DATA:vhud\n4000 - 6000 : videoarena, DATA:video\n"
            "\nobjects by size\n4000 (2000) : videoarena, DATA:video\n"
            "3000 (0500) : hud, DATA:vhud\n2000 (0001) : start, NATIVE_CODE:code\n"
        )
        labels = "al 2000 .start\nal 3000 .hud\nal 4000 .videoarena\n"
        _, report = rom.convert(data, mapping, labels, "videoarena")
        self.assertEqual(
            report["omitted_bss"], [{"name": "hud", "range": [0x3000, 0x3500], "kind": "DATA:vhud"}]
        )
        self.assertEqual(report["low_ranges"], [[0x2000, 0x2001]])
        # BSS can contain zero padding. Reject any initialized data in the gap.
        rom.convert(data + rom.segment(0x3000, b"\0"), mapping, labels, "videoarena")
        with self.assertRaisesRegex(ValueError, "initialized bytes"):
            rom.convert(data + rom.segment(0x3000, b"\x5a"), mapping, labels, "videoarena")
        with self.assertRaisesRegex(ValueError, "missing source bytes"):
            rom.convert(data, mapping.replace("BSS, vhud", "DATA, vhud"), labels, "videoarena")
        with self.assertRaisesRegex(ValueError, "exact uninitialized"):
            rom.convert(data, mapping.replace("BSS, video", "DATA, video"), labels, "videoarena")


if __name__ == "__main__":
    unittest.main(verbosity=2)
