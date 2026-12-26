"""Exercise the release's 6502 front end, including real input_poll and ui_getin.

Start at the first splash after executing the staged loader and CRT. Only the
presentation and the waits are skipped. The emulator tests cover timing/video.
"""

import unittest

from py65.devices.mpu6502 import MPU
from startup import execute
from xex import verify


class FrontEnd(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        verify()
        bus, cls.sy, cpu = execute()
        cls.initial = bytes(bus.ram)
        cls.sp = cpu.sp
        cls.pc = cpu.pc

    def setUp(self):
        self.reset_game()

    def reset_game(self):
        self.ram = bytearray(self.initial)
        self.cpu = MPU(memory=self.ram, pc=self.pc)
        self.cpu.sp = self.sp

    def rts(self):
        self.cpu.pc = (self.cpu.stPopWord() + 1) & 0xFFFF

    def poll(self, *, start=False, fire=False, key=None, directions=0):
        ram, cpu = self.ram, self.cpu
        ram[0xD300] = 0xFF ^ directions
        ram[0xD010] = int(not fire)
        ram[0xD01F] = 7 ^ int(start)
        ram[0xD20F] = 12 if key is None else 8
        ram[0xD209] = key or 0
        caller = cpu.pc
        cpu.stPushWord(caller - 1)
        cpu.pc = self.sy["input_poll"]
        for _ in range(500):
            cpu.step()
            if cpu.pc == caller:
                return
        self.fail("input_poll did not return")

    def menu(self, *, second=None, **tap):
        # A previous game's event can still be queued at ui_splash.
        sy, cpu = self.sy, self.cpu
        self.poll()
        title = False
        for _ in range(100000):
            if cpu.pc == sy["ui_splash"]:
                self.rts()
            elif cpu.pc == sy["ui_title"]:
                title = True
                if tap:
                    self.poll(**tap)
                    self.poll()
                self.rts()
            elif cpu.pc in (sy["long_delay"], sy["ui_idle"]):
                # The next frame may arrive while still in a title delay.
                if title and second:
                    self.poll(**second)
                    self.poll()
                    second = None
                elif cpu.pc == sy["ui_idle"]:
                    self.assertTrue(title)
                    return "wait"
                self.rts()
            elif cpu.pc == sy["ui_level_start"]:
                return "play"
            else:
                cpu.step()
        self.fail(f"menu timed out at {cpu.pc:04x}")

    def test_cold_high(self):
        sv = self.sy["score_line"]
        self.assertEqual(self.menu(), "wait")
        self.assertEqual(self.ram[sv + 16 : sv + 21], b"00000")

    def finish_game(self, hi, score, other=("00000",) * 4):
        # Exercise the actual rank comparison, insertion, and score publication.
        sy, cpu = self.sy, self.cpu
        sv, table = sy["score_line"], sy["dx_flow_records"]
        self.ram[sv : sv + 5] = score.encode()
        self.ram[sv + 16 : sv + 21] = hi.encode()
        for row, digits in enumerate((hi, *other)):
            begin = table + 12 * row
            self.ram[begin : begin + 12] = f"{row + 1} OLD {digits}\0".encode()
        skip = {
            sy[name]
            for name in (
                "dx_view_hud_mode",
                "dx_audio_play",
                "dx_view_hide",
                "dx_view_page_open",
                "dx_view_page_show",
                "dx_view_putchar",
                "dx_pump",
                "wait_n",
            )
        }
        caller = cpu.pc
        cpu.stPushWord(caller - 1)
        cpu.pc = sy["ui_over"]
        for _ in range(100000):
            if cpu.pc == caller:
                return bytes(self.ram[table : table + 12])
            if cpu.pc == sy["entry"]:
                self.ram[sy["name"] : sy["name"] + 3] = b"NEW"
                self.rts()
            elif cpu.pc in skip:
                self.rts()
            else:
                cpu.step()
        self.fail(f"game over timed out at {cpu.pc:04x}")

    def test_high(self):
        for hi, score in (
            ("01239", "01231"),
            ("01231", "01239"),
            ("01231", "01231"),
            ("09999", "10000"),
            ("10000", "09999"),
            ("00003", "00000"),
        ):
            with self.subTest(hi=hi, score=score):
                self.reset_game()
                sv = self.sy["score_line"]
                best = max(hi, score)
                name = "NEW" if score > hi else "OLD"
                self.assertEqual(self.finish_game(hi, score), f"1 {name} {best}\0".encode())
                self.assertEqual(
                    self.ram[sv + 16 : sv + 21], best.encode(), "HI on the records page"
                )
                self.assertEqual(self.menu(), "wait")
                self.assertEqual(self.ram[sv + 8 : sv + 13], score.encode())
                self.assertEqual(self.ram[sv : sv + 5], b"00000")
                self.assertEqual(self.ram[sv + 16 : sv + 21], max(hi, score).encode())

    def test_full_table(self):
        # Ties go after older entries. An equal fifth place cannot displace
        # the last player. Check the names and row numbers as well as HI.
        original = ("12345", "12344", "12343", "12342", "12340")
        table, hi = self.sy["dx_flow_records"], self.sy["score_line"] + 16
        for score, index in (
            ("99999", 0),
            ("12345", 1),
            ("12344", 2),
            ("12343", 3),
            ("12341", 4),
            ("12340", 5),
            ("00000", 5),
        ):
            with self.subTest(score=score):
                self.reset_game()
                self.finish_game(original[0], score, original[1:])
                rows = [("OLD", digits) for digits in original]
                rows.insert(index, ("NEW", score))
                expected = "".join(
                    f"{i} {name} {digits}\0" for i, (name, digits) in enumerate(rows[:5], 1)
                )
                self.assertEqual(self.ram[table : table + 60], expected.encode())
                self.assertEqual(self.ram[hi : hi + 5], rows[0][1].encode())

    def test_start_during_title(self):
        self.assertEqual(self.menu(start=True), "play")

    def test_fire_during_title(self):
        self.assertEqual(self.menu(fire=True), "play")

    def test_old_key_discarded(self):
        for event in (0x20, 0x85):
            with self.subTest(event=event):
                self.reset_game()
                self.ram[self.sy["input_ev"]] = event
                self.assertEqual(self.menu(), "wait")
                self.assertEqual(self.ram[self.sy["level"]], 1)

    def test_space_during_title(self):
        self.assertEqual(self.menu(key=0x21), "wait")
        self.assertEqual(self.ram[self.sy["level"]], 2)

    def test_select_then_start(self):
        for action in ({"start": True}, {"fire": True}):
            with self.subTest(action=action):
                self.reset_game()
                self.assertEqual(self.menu(key=0x21, second=action), "play")
                self.assertEqual(self.ram[self.sy["level"]], 2)
                self.assertEqual(self.ram[self.sy["nguards"]], 2)

    def test_two_distinct_spaces(self):
        self.assertEqual(self.menu(key=0x21, second={"key": 0x21}), "wait")
        self.assertEqual(self.ram[self.sy["level"]], 3)

    def initials(self, actions):
        sy, cpu = self.sy, self.cpu
        cpu.stPushWord(0x6FF)
        cpu.pc = sy["entry"]
        frames = iter(actions)
        for _ in range(150000):
            if cpu.pc == 0x700:
                return bytes(self.ram[sy["name"] : sy["name"] + 3])
            if cpu.pc == sy["dx_wait_frame"]:
                sample = next(frames, None)
                if sample is None:
                    self.fail("initials were not accepted")
                self.poll(**sample)
                self.rts()
            elif cpu.pc in (sy["draw_name"], sy["dx_view_hud_frame"]):
                self.rts()
            else:
                cpu.step()
        self.fail("initials timed out")

    def test_initials(self):
        # Ignore a held button, edit A -> B, advance, go back, then C/Z/B.
        for mode, up, down, left, ok, alt in (
            (
                "stick",
                {"directions": 1},
                {"directions": 2},
                {"directions": 4},
                {"fire": True},
                {"fire": True},
            ),
            (
                "keyboard",
                {"key": 0x0A},
                {"key": 0x22},
                {"key": 0x00},
                {"key": 0x21},
                {"start": True},
            ),
        ):
            with self.subTest(mode=mode):
                self.reset_game()
                actions = [
                    ok,
                    ok,
                    {},
                    up,
                    {},
                    ok,
                    ok,
                    {},
                    left,
                    {},
                    up,
                    {},
                    alt,
                    {},
                    down,
                    {},
                    ok,
                    {},
                    up,
                    {},
                    alt,
                ]
                self.assertEqual(self.initials(actions), b"CZB")

    def test_initials_repeat_and_wrap(self):
        for mode, up, down, ok in (
            ("keyboard", {"key": 0x0A}, {"key": 0x22}, {"key": 0x21}),
            ("stick", {"directions": 1}, {"directions": 2}, {"fire": True}),
        ):
            for frames, letter in ((15, "B"), (16, "C"), (19, "C"), (20, "D")):
                with self.subTest(mode=mode, frames=frames):
                    self.reset_game()
                    actions = (
                        [{}] + [up] * frames + [{}, ok, {}, down, {}, up, {}, ok, {}, down, {}, ok]
                    )
                    self.assertEqual(self.initials(actions), f"{letter}AZ".encode())

    def test_demo_start(self):
        for action, play in (
            ({"start": True}, 1),
            ({"fire": True}, 1),
            ({"directions": 1}, 0),
            ({"key": 0x21}, 0),
        ):
            with self.subTest(action=action):
                self.reset_game()
                self.ram[self.sy["demo_on"]] = 1
                self.poll(**action)
                self.poll()
                self.assertEqual(self.ram[self.sy["demo_abort"]], 1)
                self.assertEqual(self.ram[self.sy["demo_fire"]], play)
