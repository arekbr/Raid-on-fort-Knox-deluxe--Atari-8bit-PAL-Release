"""Check vault graphics on both playfields during simulated vertical blanks."""

import unittest
from struct import unpack_from

from startup import execute


class Game:
    def __init__(self):
        self.bus, self.sy, self.m = execute()
        self.bus.armed = False
        self.bus.events.clear()
        self.bus.screen_events.clear()
        self.bus.ram[0xD40B] = 150
        self.committing = False

    def call(self, name):
        m = self.m
        b = self.bus
        stop, sp = m.pc, m.sp
        start = m.processorCycles
        m.stPushWord((stop - 1) & 65535)
        m.pc = self.sy[name]
        for _ in range(2000000):
            if (m.pc, m.sp) == (stop, sp):
                return m.processorCycles - start
            if m.pc == self.sy["dx_pump"]:
                if b.ram[self.sy["pending"]] != 255:
                    assert not self.committing
                    self.committing = True
                    zp = bytes(b.ram[:256])
                    regs = m.a, m.x, m.y, m.p
                    self.call("dx_video_vbi_commit")
                    b.ram[:256] = zp
                    m.a, m.x, m.y, m.p = regs
                    self.committing = False
                m.pc = (m.stPopWord() + 1) & 65535
                continue
            assert b[m.pc], ("BRK", name, hex(m.pc))
            m.step()
        raise RuntimeError("no return " + name)

    def byte(self, name, value):
        self.bus.ram[self.sy[name]] = value

    def game(self, maze):
        self.byte("maze_index", maze)
        self.byte("drawn_maze", 255)
        self.byte("drawn_pal", 255)
        self.call("ui_splash")
        assert self.bus.ram[self.sy["scene_map"]] == maze

    def state(self, states, cell, pos):
        a = self.sy["drawn"]
        self.bus.ram[a : a + 9] = bytes(states)
        self.byte("gl_cell", cell)
        self.byte("gl_pos", pos)

    def arena(self):
        return bytes(self.bus.ram[0x4000:0x6000])


class VaultTests(unittest.TestCase):
    def test_both_playfields(self):
        game = Game()
        ram, sy = game.bus.ram, game.sy
        indices = [unpack_from("<4H", ram, sy["dx_scene_gold_indices"] + 8 * i) for i in range(9)]
        assert len({index for tile in indices for index in tile}) == 36
        for first, right, below, corner in indices:
            assert (right, below, corner) == (first + 1, first + 40, first + 41)
            assert first % 40 < 39 and corner < 1000

        def show(states, glint=255, phase=0):
            """Apply the reference tile codes to a copy of the previous arena."""
            game.state(states, glint, phase)
            expected = bytearray(game.arena())
            previous = ram[sy["front"]]
            game.call("dx_view_hide")
            active = ram[sy["front"]]
            assert active in (0, 1) and active != previous
            assert ram[sy["dx_video_error"]] == 0
            for cell, state in enumerate(states):
                offset = 12 * cell + 4 * state
                tile = bytearray(codes[offset : offset + 4])
                if cell == glint and state < 2:
                    column = cell if cell < 3 else cell - 3
                    tile[2 + phase // 2] = codes[108 + 8 * column + 4 * state + phase]
                for index, value in zip(indices[cell], tile):
                    expected[4096 + 1024 * active + index] = value
            assert game.arena() == expected, (maze, active, glint, phase, states)

        count = 0
        for maze in range(4):
            game.game(maze)
            source = sy[f"dx_scene_m{maze}_gold"]
            codes = bytes(ram[source : source + 156])
            assert max(codes) < 104
            # The glint animation visits the upper and lower vaults only.
            for cell in (0, 1, 2, 6, 7, 8):
                for state in range(3):
                    states = [(state + i - cell) % 3 for i in range(9)]
                    for phase in range(4):
                        for _ in range(2):
                            show(states, cell, phase)
                            count += 1
            for _ in range(2):
                show([0] * 9)
                count += 1

        # Only cell zero changes. Corrupt its address or one code in the local
        # CPU fixture. A failed patch must neither draw nor consume its key.
        before = game.arena()
        cache = sy["gold_cache"]
        keys = bytes(ram[cache : cache + 18])
        game.state([1] + [0] * 8, 255, 0)
        faults = [(sy["dx_scene_gold_indices"], (959).to_bytes(2, "little"))]
        faults += [(source + 4 + i, bytes([104])) for i in range(4)]
        for address, invalid in faults:
            old = ram[address : address + len(invalid)]
            ram[address : address + len(invalid)] = invalid
            game.call("gold_patch")
            assert ram[sy["dx_video_error"]] == 32
            assert game.arena() == before and bytes(ram[cache : cache + 18]) == keys
            game.byte("dx_video_error", 0)
            ram[address : address + len(invalid)] = old
        for _ in range(2):
            show([1] + [0] * 8)
        assert game.arena() != before
        self.assertEqual(count, 584)
        self.assertEqual(len(faults), 5)
