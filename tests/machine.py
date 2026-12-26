"""A 6502 bus with OS and BASIC overlays for loader tests."""

import struct

from py65.devices.mpu6502 import MPU


class Bus:
    def __init__(self, pb=0xFD):
        self.ram = bytearray((i * 29 + (i >> 8) * 17 + 41) & 255 for i in range(65536))
        self.pb, self.nmien = pb, 64
        self.hardware_writes = []

    def __getitem__(self, address):
        if address == 0xD301:
            return self.pb
        if self.pb & 1 and (0xC000 <= address < 0xD000 or 0xD800 <= address):
            return 0xE7
        if not self.pb & 2 and 0xA000 <= address < 0xC000:
            return 0xB6
        return self.ram[address]

    def __setitem__(self, address, value):
        if 0xD000 <= address < 0xD800:
            self.hardware_writes.append((address, value))
            if address == 0xD301:
                self.pb = value
            elif address == 0xD40E:
                self.nmien = value
        elif self.pb & 1 and (0xC000 <= address < 0xD000 or 0xD800 <= address):
            pass  # The ROM hides the underlying RAM during these writes.
        elif not self.pb & 2 and 0xA000 <= address < 0xC000:
            pass
        else:
            self.ram[address] = value


def init(bus, flags=0):
    cpu = MPU(memory=bus, pc=0x5F00)
    cpu.sp = 0xE0
    cpu.a, cpu.x, cpu.y, cpu.p = 0x53, 0x79, 0xB2, flags | 0x20
    state = cpu.sp, cpu.a, cpu.x, cpu.y, cpu.p & 0xCF
    active_stack = bus.ram[0x1E1:0x200]
    cpu.stPushWord(0x1EFF)
    for _ in range(200000):
        if cpu.pc == 0x1F00:
            break
        assert bus[cpu.pc], f"BRK at {cpu.pc:04x}"
        cpu.step()
    else:
        raise AssertionError("INIT did not return")
    assert (cpu.sp, cpu.a, cpu.x, cpu.y, cpu.p & 0xCF) == state, "CPU not preserved"
    assert bus.ram[0x1E1:0x200] == active_stack, "active caller stack changed"
    assert bus.nmien == 64, "NMI not restored"


def records(blob):
    # Parse records independently to catch mistakes in the writer.
    assert blob[:2] == b"\xff\xff"
    cursor = 2
    while cursor < len(blob):
        start, end = struct.unpack_from("<HH", blob, cursor)
        assert start <= end
        cursor += 4
        data = blob[cursor : cursor + end - start + 1]
        assert len(data) == end - start + 1
        yield start, data
        cursor += len(data)
    assert cursor == len(blob)
