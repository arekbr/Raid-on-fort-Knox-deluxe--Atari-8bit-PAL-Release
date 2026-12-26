"""Encode the title message for the two halves of the scrolling font."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / "assets" / "font.bin"
SOURCE = ROOT / "assets" / "scroll.txt"
OUTPUT = ROOT / "build" / "scroll.bin"
# Each 8-pixel letter becomes a pair of ANTIC characters. Codes 0-63 fit in
# that table. The status panel also uses glyph 64 as the life icon.
LOWER = dict(zip("aceknors", (27, 28, 29, 30, 31, 34, 37, 60)))
LENGTH = 251


def index(code):
    return code - 64 if 65 <= code <= 90 else code


def encode(message, font):
    if len(font) != 65 * 8:
        raise ValueError("Expected 65 eight-row glyphs")
    words = [line.strip() for line in message.splitlines() if line.strip()]
    text = "   ".join(words)
    if not text or len(text) > LENGTH - 3:
        raise ValueError(f"Supply between 1 and {LENGTH - 3} characters including gaps")
    result = bytearray()
    for ch in text.ljust(LENGTH):
        if ch not in " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789()-!+.:" and ch not in LOWER:
            raise ValueError(f"Unsupported scroll character {ch!r}")
        code = LOWER.get(ch, ord(ch))
        pos = index(code) * 8
        if ch != " " and not any(font[pos : pos + 8]):
            raise ValueError(f"Empty glyph for {ch!r}")
        result.append(code)
    return bytes(result) + b"\x00"


if __name__ == "__main__":
    data = encode(SOURCE.read_text(encoding="ascii"), FONT.read_bytes())
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_bytes(data)
