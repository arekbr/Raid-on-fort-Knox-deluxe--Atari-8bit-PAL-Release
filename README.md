# Raid on Fort Knox Deluxe

**Deluxe Edition 1.0 for Atari XL/XE · PAL · 64 KB · One player**

[**Download the game**](release/raid-on-fort-knox-atari-deluxe-1.0.zip?raw=1) · [Player guide](PLAY.txt) · [SHA-256](release/SHA256SUMS)

The guards speed up the moment you take a gold bar. Pick your escape
route first, then make a run for the dollar sign at the top of the shaft.
You can carry one bar at a time. Empty all three vaults to reach the next
maze.

![Fort Knox on the title screen](docs/title.png) ![Three guards chasing the player through the maze](docs/chase.png)

## Play

Unpack the ZIP and load **Raid-on-Fort-Knox-Deluxe.xex** on a PAL Atari
XL/XE with at least 64 KB of RAM. Use a loader that runs INIT segments.
If it needs an 8.3 filename, rename the game to `ROFKDX.XEX`.

| Action | Joystick in port 1 | Atari keyboard |
| --- | --- | --- |
| Choose a starting level from 1 to 4 | | Space |
| Start from the menu or demo | Fire | START |
| Read credits | | Hold C on the title screen |
| Move | Stick | P up, L left, semicolon right, period down |
| Toggle the bass | | M |

Start on level 1. Head down the shaft on the right and take the first
left. Hold the next direction just before a junction. Each unit left on
the timer when you return with gold earns a point. Clearing a maze adds
100 points per guard. You start with three lives and earn an extra life
at 1,000 points.

There are four maze layouts and up to three guards. The game keeps the
five best scores in memory. Use up and down to choose a letter, Fire to
accept it and left to go back.

In Atari800, press F4 for START. To launch the game from a terminal, run

```sh
atari800 -xl -pal -nobasic -run Raid-on-Fort-Knox-Deluxe.xex
```

## Build

Use Git, GNU Make, Python 3.10 or later, CMake 3.15 or later and a C++17
compiler. Linux builds of Oscar64 also need the X11 development headers.
Run these commands from the repository root on macOS or Linux.

```sh
make toolchain
make
```

The first command builds [Oscar64 at 7841154](https://github.com/drmortalwombat/oscar64/tree/7841154a5b75bde6f9839e6e584ca3f7529019d7)
and fetches the [Atari XL/XE library at d77a774](https://github.com/arekbr/oscar64-atari-include/tree/d77a774063f4017b79e2c532607c129b775759e0)
into `.tools/`. You can also set `OSCAR64` to an existing compiler and
`ATARI_INCLUDE` to the directory containing `atari/pmdirect.h`.

The game starts in [src/main.c](src/main.c). The [title message](assets/scroll.txt),
font, sprites, compressed screens and maze data are in [assets](assets).
The compiler produces an intermediate file called `build/native.xex`.
The [loader builder](tools/xex.py) uses the video buffer as temporary
storage while it copies data into RAM under the OS ROM.

Run **`build/Raid-on-Fort-Knox-Deluxe.xex`** on the Atari. Use `make clean`
to remove the build products while keeping the toolchain.

## Tests and packaging

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install py65==1.2.0
make check
```

The tests run compiled 6502 code and cover loading, startup, menus, the
scrolling credits and the vaults. They also compare the executable and
the player ZIP byte for byte with the 1.0 release.

For full games in [Atari800 5.2.0](https://github.com/atari800/atari800/tree/fefb7d4ae07d0662990ea4a26b0eecb407c7afaf),
install a C compiler, Autoconf, Automake and tar, then run

```sh
make emulator
make smoke
```

The emulator starts each scenario from the game in the ZIP. The tests
use keyboard and joystick input to check the demo, scoring, guard
pursuit, all four mazes and high score entry. They run with AltirraOS.
To repeat them with XL OS revision 2, set `ATARI_ROMS` to a directory
containing your `ATARIXL.ROM`. If you already have the 5.2.0 shared
library, set `LIBATARI800` to its path and skip `make emulator`.

`make release` runs `make check` and writes the player ZIP and
`SHA256SUMS` to `build/`. The digest of the 1.0 download is in
[release/SHA256SUMS](release/SHA256SUMS).

## Credits

Original VIC-20 game developed by **John Moynihan**. Original game (C) Commodore 1982.

The *VIC-20 Contract Report – ROM Cartridge Software* dated May 5, 1982 lists Moynihan as the developer of cartridge VIC 1913 and gives *Bank Robber* as the earlier title.

[Oscar64](https://github.com/drmortalwombat/oscar64) by **drmortalwombat and contributors** compiles the game.
The port uses the [Oscar64 Atari XL/XE library](https://github.com/arekbr/oscar64-atari-include).
The player ZIP includes the [GNU General Public License, version 3](licenses/GPL-3.0.txt) supplied with both projects.

The Atari edition builds on the C64 Deluxe version. The [6502 decoder](src/dx_zx0.c)
adapts [John Brandwood's 2021 implementation](https://github.com/emmanuel-marty/salvador/blob/1662b625a8dcd6f3f7e3491c88840611776533f5/asm/6502/zx0_6502.asm)
of Einar Saukas's ZX0 format. The player ZIP includes the
[Boost Software License 1.0](licenses/BSL-1.0.txt).

Hold **C** on the title screen to keep the [credits](docs/credits.png) scrolling.

## License

Our own code in this repository is available under the [MIT License](LICENSE). That covers the source, tools, tests and build files.

The license does not cover the Raid on Fort Knox name, graphics, sound or maze data, including the copies in `assets`, the player ZIP and the screenshots. Rights in the original game belong to their owners. Original game (C) Commodore 1982. This is a free fan-made port, not affiliated with or endorsed by Commodore.

Oscar64, the Atari XL/XE library and the ZX0 decoder in `src/dx_zx0.c` and `src/dx_zx0.h` keep their own licenses: [licenses/GPL-3.0.txt](licenses/GPL-3.0.txt) and [licenses/BSL-1.0.txt](licenses/BSL-1.0.txt).
