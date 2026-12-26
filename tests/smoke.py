"""Run each PAL scenario from cold boot in a fresh emulator process."""

import os
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from xex import PLAYER, PROGRAM

SCENARIOS = (
    (),
    ("--stick",),
    ("--tour",),
    ("--expired",),
    ("--chase",),
    ("--scroll",),
    ("--ranking",),
    ("--negative",),
    ("--quick", "start"),
    ("--quick", "fire"),
)


def run(library, roms):
    systems = [("--rom", "altirra")]
    if roms:
        systems.append(("--rom", "rev2", "--os-rom", str(Path(roms) / "ATARIXL.ROM")))
    with TemporaryDirectory() as temp:
        game = Path(temp) / PROGRAM.name
        with ZipFile(PLAYER) as archive:
            game.write_bytes(archive.read(PROGRAM.name))
        if game.read_bytes() != PROGRAM.read_bytes():
            raise ValueError("The player ZIP and the compiled game differ")
        play = [
            sys.executable,
            "-B",
            str(Path(__file__).with_name("play.py")),
            "--library",
            library,
            "--xex",
            str(game),
        ]
        for system in systems:
            for args in SCENARIOS:
                subprocess.run([*play, *system, *args], check=True, timeout=180)


if __name__ == "__main__":
    run(sys.argv[1], os.environ.get("ATARI_ROMS"))
