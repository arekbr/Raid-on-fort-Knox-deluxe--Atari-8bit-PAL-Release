"""Replay a game from power-on with libatari800 5.2.0. No writes to Atari memory.

Each token in inputs.json is a button and its duration in PAL frames.
A dot waits, uppercase letters are the four directions, FIRE and START.
Lowercase p/l/m and semicolon are keys, s is Space and a comma presses the period key.
The two operating systems have different boot times and different chase routes.
"""

import argparse
import ctypes as ct
import json
import os
import tempfile
import zlib
from pathlib import Path

from scroll import FONT, SOURCE, encode, index
from xex import NATIVE, PROGRAM, symbols, verify

INPUTS = Path(__file__).resolve().with_name("inputs.json")

# input_template_t from src/libatari800/libatari800.h (20 bytes).
BUTTONS = {
    ".": (0, 0),
    "S": (5, 1),
    "F": (9, 1),
    "U": (8, 1),
    "D": (8, 2),
    "L": (8, 4),
    "R": (8, 8),
    "p": (1, 0x0A),
    ",": (1, 0x22),
    "l": (0, ord("l")),
    ";": (1, 0x02),
    "s": (1, 0x21),
    "m": (1, 0x25),
    "c": (1, 0x12),
}


def sample(button):
    keys = (ct.c_ubyte * 20)()
    offset, value = BUTTONS[button]
    keys[offset] = value
    return keys


class Motion:
    """Track PAL interrupts and buffer swaps on both legs of every trip."""

    def __init__(self, ram, symbols):
        self.ram = ram
        self.sy = symbols
        self.vbi = None
        self.previous = None
        self.steady = self.legs = self.updates = 0

    def word(self, name):
        addr = self.sy[name]
        return self.ram[addr] | (self.ram[addr + 1] << 8)

    def sample(self, frame):
        ram, sy = self.ram, self.sy
        vbi = self.word("dx_main_vbis")
        if self.vbi is not None:
            assert ((vbi - self.vbi) & 0xFFFF) == 1, f"VBI gap on frame {frame}"
        self.vbi = vbi
        # Entering a level rewrites the HUD. Picking up gold fills the bar
        # in chunks. At the shaft (cell 19) the game plays a sound and
        # counts the remaining time. Those actions can hold the playfield.
        if (
            ram[sy["hud_mode"]] != 2
            or ram[sy["mode"]] >= 2
            or ram[sy["flow"]]
            or ram[sy["dx_flow_active"]]
            or ram[sy["dx_title_on"]]
            or self.word("pp") - sy["shadow"] == 19
            or ram[sy["bottom_dirty"]]
            or abs(ram[sy["bar_drawn"]] - ram[sy["bar"]]) > 1
        ):
            self.steady = 0
            return
        # Allow one full VBI to consume the first publication after a hold.
        # Select intervals from game state alone, independently of front.
        self.steady += 1
        front = ram[sy["front"]]
        if self.steady >= 3:
            assert front in (0, 1) and front == (self.previous ^ 1), (
                f"Playfield did not alternate on frame {frame}"
            )
            if self.steady == 3:
                self.legs += 1
            self.updates += 1
        self.previous = front


def check_scroll(core, advance, first):
    """Compare every visible bit through two wraps without stopping ANTIC."""
    font = FONT.read_bytes()
    text = encode(SOURCE.read_text(encoding="ascii"), font)[:-1]

    core.libatari800_get_screen_ptr.restype = ct.c_void_p
    strips = []
    for y in range(8):
        row = bytearray()
        for letter in text:
            bits = font[index(letter) * 8 + y]
            for bit in range(8):
                ink = 12 if bits & (128 >> bit) else 0
                row.extend((ink, ink))
        strips.append(bytes(320) + row * 4)

    end = 160 + 2 * len(text) * 8 + 16
    idle, hold = sample("."), sample("c")
    for frame in range(1, first + end):
        # Hold C to read the entire message past the 500-frame title timeout.
        advance(idle if frame <= 240 else hold)
        if frame < first - 1:
            continue
        # First ink is visible for two frames, then one color clock per PAL frame.
        x = 2 * max(2, frame - first + 1)
        # libatari800 5.2.0 exposes a 384 x 240 screen of Atari color indices.
        screen = core.libatari800_get_screen_ptr()
        for y, strip in enumerate(strips):
            pixels = ct.string_at(screen + (222 + y) * 384 + 32, 320)
            expected = bytes(320) if frame < first else strip[x : x + 320]
            if pixels != expected:
                raise AssertionError(f"Scroll mismatch at frame {frame}, row {y}")
    return end


def check_record_prompt(core, interactive):
    """The last line invites the player to start only from the menu."""
    core.libatari800_get_screen_ptr.restype = ct.c_void_p
    screen = core.libatari800_get_screen_ptr()

    def has_ink(y):
        return any(any(ct.string_at(screen + row * 384 + 32, 320)) for row in range(y, y + 14))

    assert has_ink(39) and has_ink(71), "Missing score table"
    assert has_ink(183) == interactive, f"Unexpected play prompt, interactive={interactive}"


def checkpoint(ram, sy, label, score, negative):
    def field(name, size, offset=0):
        addr = sy[name] + offset
        return ram[addr : addr + size].decode("ascii")

    def check(**expected):
        for name, value in expected.items():
            actual = ram[sy[name]]
            if value != actual:
                raise AssertionError(f"{label} {name} expected {value}, got {actual}")

    check(dx_main_stage=4, dx_main_error=0, dx_video_error=0)
    if negative:
        check(dx_title_on=1, dx_flow_active=1, hud_mode=1, demo_on=0)
        return
    if label == "first":
        check(nguards=1, maze_index=1, lives=2, hud_mode=2, demo_on=0)
        assert field("score_line", 5) == field("score_line", 5, 16) == "00000"
    elif label.startswith("chase-"):
        check(level=3, maze_index=3, nguards=3, lives=2, hud_mode=2, flow=0, demo_on=0)
        assert field("score_line", 5) == "00000"
        vaults = ram[sy["vault"] : sy["vault"] + 3]
        if label == "chase-home":
            check(carry=0, bar=0, gspeed=3)
            assert sorted(vaults) == [2, 3, 3]
        else:
            assert vaults == bytes([3, 3, 3])
            if label == "chase-start":
                check(carry=0, bar=0)
            elif label == "chase-pickup":
                check(bar=159, gspeed=2)
                assert ram[sy["carry"]] in (1, 2, 3)
            else:
                check(bar=0, gspeed=1)
                assert ram[sy["carry"]] in (1, 2, 3)
    elif label == "quick":
        check(
            level=2, nguards=2, maze_index=2, lives=2, hud_mode=2, flow=0, demo_on=0, dx_step_live=1
        )
        assert ram[sy["vault"] : sy["vault"] + 3] == bytes([2, 2, 2])
        assert field("score_line", 5) == "00000"
    elif label == "second":
        check(nguards=2, maze_index=2, lives=2, hud_mode=2, flow=0)
        assert field("score_line", 5) == score
        assert ram[sy["vault"] : sy["vault"] + 3] == bytes([2, 2, 2])
    elif label.startswith("stage-"):
        stage = int(label[-1])
        check(
            nguards=3,
            maze_index=stage % 4,
            dx_flow_stage=stage,
            lives=3,
            extra_latch=1,
            hud_mode=2,
            flow=0,
            carry=0,
            bar=0,
            demo_on=0,
        )
        assert field("score_line", 5) == score
        assert ram[sy["vault"] : sy["vault"] + 3] == bytes([3, 3, 3])
    elif label in ("expired", "delivered"):
        waiting = label == "expired"
        check(lives=2, hud_mode=2, flow=0, bar=0, carry=int(waiting), gspeed=1 if waiting else 3)
        assert field("score_line", 5) == "00000"
        assert ram[sy["vault"] : sy["vault"] + 3] == bytes([int(waiting), 1, 1])
    elif label.startswith("crash-"):
        check(lives=int(label[-1]), flow=1)
    elif label == "entry":
        check(hud_mode=4)
        assert field("name", 3) == "AAA" and field("dx_flow_records", 11) == "1 --- 00000"
    elif label == "records":
        check(hud_mode=4)
    elif label == "returned":
        check(dx_title_on=1, dx_flow_active=1, bass_on=1)
    elif label == "bass":
        check(dx_title_on=1, bass_on=0)
    elif label == "menu-records":
        check(dx_flow_active=1, dx_flow_page=2, hud_mode=0, bass_on=1, demo_on=0)
    elif label == "demo":
        check(demo_on=1, hud_mode=2, bass_on=1)
    elif label in ("again", "restart"):
        check(nguards=1, maze_index=1, lives=2, demo_on=0, carry=0, bar=0, hud_mode=2)
        if label == "restart":
            assert field("score_line", 5) == field("score_line", 5, 8) == "00000"
    else:
        raise ValueError(f"Unexpected checkpoint {label}")
    if label in ("entry", "records"):
        assert field("score_line", 5) == field("score_line", 5, 16) == score
    if label in ("records", "returned", "bass", "menu-records", "demo", "again"):
        assert field("dx_flow_records", 12) == f"1 CZB {score}\0"
    if label in ("returned", "bass", "menu-records", "demo", "again"):
        assert field("score_line", 5, 8) == field("score_line", 5, 16) == score
        assert field("score_line", 5) == "00000"


def check_ranking(memory, sy, advance, tape):
    """Keep playing without resetting. Equal scores must retain arrival order."""

    def play(sequence):
        for token in sequence.split():
            keys = sample(token[0])
            for _ in range(int(token[1:])):
                advance(keys)
        assert memory[sy["dx_main_stage"]] == 4
        assert memory[sy["dx_main_error"]] == memory[sy["dx_video_error"]] == 0

    def check_table():
        addr = sy["dx_flow_records"]
        expected = "".join(f"{i} {name} {score}\0" for i, (score, name) in enumerate(best, 1))
        actual = bytes(memory[addr : addr + 60])
        assert actual == expected.encode("ascii"), (actual, expected)
        hi = sy["score_line"] + 16
        assert bytes(memory[hi : hi + 5]).decode("ascii") == best[0][0]

    best = [("00000", "---")] * 5
    games = tape["games"]
    assert len(games) == 8
    for game, letter in zip(games, "ABCDEFGH", strict=True):
        play(game["moves"])
        assert memory[sy["dx_title_on"]] == memory[sy["dx_flow_active"]] == 1
        last = sy["score_line"] + 8
        score = bytes(memory[last : last + 5]).decode("ascii")
        assert score == game["score"], (letter, score, game["score"])
        best.append((score, letter + "AA"))
        best.sort(key=lambda result: result[0], reverse=True)
        best.pop()
        check_table()

    # Abort a demo with a bar in hand. Only the table and HI should survive.
    play(tape["demo"])
    assert memory[sy["demo_on"]] and memory[sy["carry"]] and memory[sy["bar"]]
    check_table()
    play(tape["restart"])
    checkpoint(memory.tobytes(), sy, "restart", best[0][0], False)
    check_table()


def run(args):
    tape = json.loads(INPUTS.read_text())[args.rom]
    native = NATIVE
    xex = args.xex
    verify(native, xex)
    sy = symbols(native)
    core = ct.CDLL(str(args.library.resolve()))
    core.libatari800_get_main_memory_ptr.restype = ct.c_void_p
    error = ct.c_int.in_dll(core, "libatari800_error_code")
    options = ["atari800", "-config", "play.cfg", "-xl", "-pal", "-nobasic", "-xl-rev", "altirra"]
    if args.rom == "rev2":
        options += ["-xlxe_rom", str(args.os_rom.resolve()), "-xl-rev", "2"]
    options += ["-run", str(xex.resolve())]
    argv = (ct.c_char_p * (len(options) + 1))(*(i.encode() for i in options))
    if not core.libatari800_init(len(options), argv):
        raise RuntimeError("libatari800 initialization failed")
    frames = 0

    def advance(keys):
        nonlocal frames
        frames += 1
        # At cold boot the OS needs a few frames to install the display list.
        if not core.libatari800_next_frame(keys) and (
            error.value != 4 or frames > tape["cold_frames"]
        ):
            raise RuntimeError(f"Frame {frames}, emulator error {error.value}")

    try:
        if args.scroll:
            count = check_scroll(core, advance, tape["scroll_frame"])
            print("PASS", args.rom, count, "scroll frames, two wraps")
            return
        labels = []
        inputs = tape["inputs"]
        if args.quick:
            # At the first visible text, tap Space, release, then immediately play.
            button = "S" if args.quick == "start" else "F"
            inputs = {"quick": f".{tape['scroll_frame']} s3 .2 {button}4 .60"}
        elif args.tour:
            inputs = {k: inputs[k] for k in ("first", "second")}
            inputs.update({k: v["moves"] for k, v in tape["tour"].items()})
        elif args.expired:
            inputs = {"first": inputs["first"], **tape["expiry"]}
        elif args.chase:
            inputs = tape["chase"]
        elif args.stick:
            # Start directly from the interactive score table. The keyboard
            # run waits for the demo and restarts with the console START key.
            del inputs["demo"]
            inputs["again"] = inputs["again"].replace("S", "F")
            inputs["records"] = inputs["records"].translate(str.maketrans("p,lsS", "UDLFF"))
        base = core.libatari800_get_main_memory_ptr()
        memory = memoryview((ct.c_ubyte * 65536).from_address(base)).cast("B").toreadonly()
        if args.ranking:
            check_ranking(memory, sy, advance, tape["ranking"])
            print(
                "PASS",
                args.rom,
                "8 games, 5 ranks, START while carrying in demo,",
                frames,
                "frames",
            )
            return
        motion = Motion(memory, sy)
        carried = pickups = deliveries = 0
        route = set()
        return_frames = 0
        for label, sequence in inputs.items():
            if args.negative:
                sequence = sequence.replace("S", ".")
            for token in sequence.split():
                keys = sample(token[0])
                for _ in range(int(token[1:])):
                    advance(keys)
                    if (args.tour or args.chase) and label not in ("first", "chase-start"):
                        motion.sample(frames)
                        current = memory[sy["carry"]]
                        if label == "chase-home" and current:
                            assert memory[sy["bar"]] == 0 and memory[sy["gspeed"]] == 1
                            cell = motion.word("pp") - sy["shadow"]
                            if cell != 19:  # stop at the entrance to the shaft
                                assert motion.steady >= 3
                                route.add(cell)
                                return_frames += 1
                        pickups += bool(current and not carried)
                        deliveries += bool(carried and not current)
                        carried = current
                        assert memory[sy["flow"]] != 1, f"Death on frame {frames}"
            score = tape["tour"][label]["score"] if label in tape["tour"] else tape["score"]
            checkpoint(memory.tobytes(), sy, label, score, args.negative)
            if label in ("records", "menu-records"):
                check_record_prompt(core, label == "menu-records")
            labels.append(label)
            if args.negative:
                break
        if args.negative:
            assert labels == ["first"]
            result = "no START"
        elif args.quick:
            assert labels == ["quick"]
            result = "Space and " + args.quick.upper() + ", level 2"
        elif args.expired:
            assert labels == ["first", "expired", "delivered"]
            result = "expired delivery, zero time points"
        elif args.chase:
            assert labels == ["chase-start", "chase-pickup", "chase-empty", "chase-home"]
            assert pickups == deliveries == 1 and motion.legs == 2
            assert motion.word("pp") - sy["shadow"] == 41
            assert len(route) >= 30 and return_frames >= 257
            result = f"3 guards, expired delivery, {return_frames - 1} intervals across {len(route)} cells"
        elif args.tour:
            assert labels == ["first", "second", "stage-3", "stage-4", "stage-5"]
            assert pickups == deliveries == 27
            assert motion.legs == 2 * deliveries, motion.legs
            assert motion.updates > 16000, motion.updates
            result = f"{deliveries} deposits, score {score}, {motion.updates} playfield swaps"
        else:
            sequence = [
                "first",
                "second",
                "crash-2",
                "crash-1",
                "crash-0",
                "entry",
                "records",
                "returned",
                "bass",
                "menu-records",
            ]
            assert labels == sequence + (["again"] if args.stick else ["demo", "again"])
            result = "CZB " + tape["score"]
        print("PASS", args.rom, result, frames, "frames", len(labels), "checks")
    finally:
        core.libatari800_exit()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library", type=Path, required=True)
    parser.add_argument("--xex", type=Path, default=PROGRAM)
    parser.add_argument("--rom", choices=("altirra", "rev2"), default="altirra")
    parser.add_argument("--os-rom", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--scroll", action="store_true", help="Compare two continuous text wraps")
    mode.add_argument("--expired", action="store_true", help="Deliver gold after the time runs out")
    mode.add_argument(
        "--chase", action="store_true", help="Return with no time bonus against three guards"
    )
    mode.add_argument("--tour", action="store_true", help="Complete all four mazes without dying")
    mode.add_argument(
        "--ranking", action="store_true", help="Check a full high-score table over eight games"
    )
    mode.add_argument(
        "--quick", choices=("start", "fire"), help="Start level 2 during the first title frames"
    )
    mode.add_argument("--stick", action="store_true", help="Enter initials with the joystick")
    mode.add_argument("--negative", action="store_true", help="Withhold START and verify the menu")
    if not __debug__:
        parser.error("This test requires Python assertions")
    args = parser.parse_args()
    args.library = args.library.resolve()
    args.xex = args.xex.resolve()
    if args.rom == "rev2":
        if not args.os_rom or not args.os_rom.is_file():
            parser.error("Supply ATARIXL.ROM with --os-rom for revision 2")
        args.os_rom = args.os_rom.resolve()
        if zlib.crc32(args.os_rom.read_bytes()) != 0x1F9CD270:
            parser.error("Expected XL OS revision 2")
    if not args.library.is_file():
        parser.error("Run make emulator or set LIBATARI800")
    # Keep any emulator configuration local to this process.
    with tempfile.TemporaryDirectory() as work:
        previous = Path.cwd()
        try:
            os.chdir(work)
            Path("play.cfg").touch()
            os.environ["HOME"] = work
            run(args)
        finally:
            os.chdir(previous)
