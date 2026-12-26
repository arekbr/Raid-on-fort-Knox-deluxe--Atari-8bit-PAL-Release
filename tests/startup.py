"""Trace the game from INIT records to its first call to ui_splash."""

import machine
from py65.devices.mpu6502 import MPU
from xex import NATIVE, PROGRAM, symbols


class Bus(machine.Bus):
    def __init__(self, live):
        super().__init__(0xFF)
        self.live = live
        self.armed = False
        self.taken = False
        self.events = []
        self.cleared = set()
        self.early = []
        self.read_before_clear = []
        self.screen = False
        self.screen_cleared = set()
        self.screen_events = []
        self.dma = 0
        self.dlist = 0
        self.dl_writes = set()
        self.blank = None
        self.blank_built = False

    def __getitem__(self, a):
        if self.armed and self.screen and 0xBC00 <= a < 0xC000:
            self.screen_events.append(("r", a))
            if not self.taken:
                raise ValueError("screen access before takeover")
            if len(self.screen_cleared) != 1024:
                raise ValueError("screen read before full clear")
        if self.armed and 0x800 <= a < 0x2000:
            self.events.append(("r", a))
            if not self.taken:
                self.early.append(("r", a))
            if a not in self.cleared:
                self.read_before_clear.append(a)
        return super().__getitem__(a)

    def __setitem__(self, a, v):
        if a == 0xD400:
            self.dma = v
        if a == 0xD402:
            self.dlist = (self.dlist & 0xFF00) | v
        if a == 0xD403:
            self.dlist = (self.dlist & 255) | (v << 8)
        if self.armed and a in (0x230, 0x231, 0xD402, 0xD403):
            self.dl_writes.add(a)
        if self.armed and self.screen and a == self.blank and v == 0x41:
            if len(self.cleared) != 6144:
                raise ValueError("blank DL before low clear")
            self.blank_built = True
        if (
            self.armed
            and self.screen
            and a == self.blank
            and not v
            and self.blank_built
            and not self.screen_cleared
        ):
            raise ValueError("low clear erased blank DL")
        if self.armed and self.screen and 0xBC00 <= a < 0xC000:
            self.screen_events.append(("w", a, v))
            if not self.taken:
                raise ValueError("screen access before takeover")
            if a not in self.screen_cleared:
                if v:
                    raise ValueError("first screen initialization is not zero")
                if not self.blank_built or self.dl_writes != {0x230, 0x231, 0xD402, 0xD403}:
                    raise ValueError("screen clear before own DL writes")
                if self.nmien or self.dma or self.ram[0x22F]:
                    raise ValueError("screen clear with NMI/DMA enabled")
                if (
                    self.dlist != self.blank
                    or int.from_bytes(self.ram[0x230:0x232], "little") != self.blank
                ):
                    raise ValueError("screen clear without own DL")
                if self.ram[self.blank : self.blank + 4] != bytes(
                    (0x41, self.blank & 255, self.blank >> 8, 0)
                ):
                    raise ValueError("screen clear with invalid blank DL")
                self.screen_cleared.add(a)
        if self.armed and a == self.live and v == 1:
            self.taken = True
            self.ram[0x800:0x2000] = b"\xa5" * 6144
            if self.screen:
                self.ram[0xBC00:0xC000] = b"\xa5" * 1024
        if self.armed and 0x800 <= a < 0x2000:
            self.events.append(("w", a, v))
            if not self.taken:
                self.early.append(("w", a, v))
            if a not in self.cleared:
                if v != 0:
                    raise ValueError("first deferred initialization is not zero")
                self.cleared.add(a)
        super().__setitem__(a, v)


def execute(refuse=False, early_write=False):
    native, staged = NATIVE, PROGRAM
    sy = symbols(native)
    bus = Bus(sy["lr_live"])
    bus.screen = 0xBC00 <= sy["shadow"] < 0xC000
    bus.blank = sy["dlblank"]
    for a, data in machine.records(staged.read_bytes()):
        assert not (a < 0x2000 and a + len(data) > 0x800), "loader overwrites DOS"
        assert not (a < 0xC000 and a + len(data) > 0xBC00), "loader overwrites old screen"
        for i, v in enumerate(data):
            bus[a + i] = v
        if a == 0x2E2:
            machine.init(bus)
    for a, v in {
        0xD302: 0x3C,
        0xD303: 0x3C,
        0x6A: 0x80 if refuse else 0xC0,
        0xD40B: 0,
        0x10: 0xC0,
    }.items():
        bus.ram[a] = v
    bus.ram[0x216:0x218] = (0xE000).to_bytes(2, "little")
    bus.ram[0x208:0x20A] = (0xC010).to_bytes(2, "little")
    before = bytes(bus.ram[0x800:0x2000])
    screen_before = bytes(bus.ram[0xBC00:0xC000])
    bus.armed = True
    m = MPU(memory=bus, pc=int.from_bytes(bus.ram[0x2E0:0x2E2], "little"))
    if early_write:
        bus[0x800] = 0
    for n in range(1000000):
        if m.pc == (sy["dx_main_halt"] if refuse else sy["ui_splash"]):
            break
        if m.pc == 0xE45C:  # Only permitted OS call in startup, after closing RR.
            if not (bus.pb & 1):
                raise ValueError("SETVBV under ROM-off")
            bus.ram[0x222] = m.y
            bus.ram[0x223] = m.x
            m.pc = (bus[0x100 + ((m.sp + 1) & 255)] | bus[0x100 + ((m.sp + 2) & 255)] << 8) + 1
            m.sp = (m.sp + 2) & 255
        else:
            if not bus[m.pc]:
                raise ValueError("startup BRK " + hex(m.pc))
            if bus.screen and bus.ram[m.pc : m.pc + 3] == b"\x8d\x0e\xd4" and m.a == 0:
                assert bus.ram[m.pc + 3 : m.pc + 5] == b"\xea\xea", "NMI0 must have two NOPs"
            m.step()
    else:
        raise ValueError("startup not complete")
    if bus.early:
        raise ValueError("deferred access before takeover " + str(bus.early[:3]))
    if refuse:
        if bus.screen_events or bytes(bus.ram[0xBC00:0xC000]) != screen_before:
            raise ValueError("refusal touched screen pool")
        if (
            bus.events
            or bytes(bus.ram[0x800:0x2000]) != before
            or bus.ram[sy["dx_main_error"]] != 1
        ):
            raise ValueError("refusal touched DOS pool")
    else:
        if len(bus.cleared) != 6144 or bus.read_before_clear:
            raise ValueError("deferred access before full clear")
        if bus.screen and len(bus.screen_cleared) != 1024:
            raise ValueError("screen clear incomplete")
        assert bus.ram[sy["dx_main_error"]] == 0 and bus.ram[sy["dx_main_stage"]] == 4
        assert bus.ram[0x222:0x224] == sy["dx_main_bridge"].to_bytes(2, "little")
        assert bus.ram[0x200:0x202] == sy["video_dli_raw"].to_bytes(2, "little")
        assert bus.nmien == 0xC0 and bus.pb & 1 == 0
    return bus, sy, m
