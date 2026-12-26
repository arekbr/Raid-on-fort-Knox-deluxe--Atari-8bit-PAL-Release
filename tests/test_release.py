"""Check the downloadable game, the two-part font and the title credits."""

import unittest
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from package import package
from scroll import FONT, SOURCE, encode
from xex import PLAYER, PROGRAM, ROOT

GAME_SHA256 = "214efa2092b598e21f3071e9d402ec51e08eb7d8e1cd52d69bd4d59514f1cf91"


class ReleaseTests(unittest.TestCase):
    def test_player_download(self):
        image = PROGRAM.read_bytes()
        self.assertEqual(sha256(image).hexdigest(), GAME_SHA256)
        self.assertEqual(len(image), 45491)
        self.assertEqual(package(), PLAYER.read_bytes())
        with ZipFile(PLAYER) as archive:
            self.assertEqual(
                archive.namelist(),
                [PROGRAM.name, "PLAY.txt", "GPL-3.0.txt", "BSL-1.0.txt"],
            )
            self.assertEqual(archive.read(PROGRAM.name), image)
            guide = archive.read("PLAY.txt").decode("ascii")
            self.assertEqual(guide, (ROOT / "PLAY.txt").read_text(encoding="ascii"))
            for name in ("John Moynihan", "Oscar64", "John Brandwood"):
                self.assertIn(name, guide)
            for name in ("GPL-3.0.txt", "BSL-1.0.txt"):
                self.assertEqual(archive.read(name), (ROOT / "licenses" / name).read_bytes())

    def test_incomplete_program(self):
        with TemporaryDirectory() as work:
            truncated = Path(work) / PROGRAM.name
            truncated.write_bytes(PROGRAM.read_bytes()[:-1])
            with self.assertRaisesRegex(ValueError, "differ"):
                package(truncated)

    def test_scroll_in_loaded_image(self):
        font = FONT.read_bytes()
        data = encode(SOURCE.read_text(encoding="ascii"), font)
        image = PROGRAM.read_bytes()
        self.assertEqual(image.count(data), 1)
        self.assertEqual(image.count(font), 1)
        self.assertEqual(len(data), 252)
        self.assertEqual(data[-1], 0)
        # Decode the stored glyph indices independently of the encoder.
        lower = {27: "a", 28: "c", 29: "e", 30: "k", 31: "n", 34: "o", 37: "r", 60: "s"}
        text = "".join(lower.get(code, chr(code)) for code in data[:-1])
        self.assertTrue(
            text.startswith("ORIGINAL BY JOHN MOYNIHAN   Oscar64")
        )
        self.assertIn("VIC-20 (C) COMMODORE 1982", text)
        self.assertTrue(text.endswith("   "))
        self.assertEqual(len({font[c * 8 : c * 8 + 8] for c in lower}), 8)

    def test_bad_font_and_text(self):
        font = FONT.read_bytes()
        for text, glyphs in (
            ("", font),
            ("A" * 249, font),
            ("?", font),
            ("B", font[:-1]),
            ("B", bytes(len(font))),
        ):
            with self.subTest(length=len(text), size=len(glyphs)), self.assertRaises(ValueError):
                encode(text, glyphs)
