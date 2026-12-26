OSCAR64 ?= .tools/local/bin/oscar64
ATARI_INCLUDE ?= .tools/atari/include
PYTHON ?= python3
LIBATARI800 ?= .tools/libatari800.so
export ATARI_ROMS

# Use the same actor count, sprite writer and sequencer layout in every module.
FLAGS := -tm=atari -O2 -g -rmp -dCC_MAX_ACTORS=4 -dCCM_ASM=1 \
         -dPMB_UNROLL15=1 -dPMD_SAME_INTERVAL=1 -dPMD_CLEAR_DIFF=1 \
         -dPMD_UNROLL_ROWS=1 -dPMD_SKIP_EMPTY=1 \
         -dPSQ_EXTENDED=1 -dPSQ_SEPARATE_BSS=0

.PHONY: all toolchain emulator check smoke release clean
all:
	@command -v "$(OSCAR64)" >/dev/null && test -f "$(ATARI_INCLUDE)/atari/pmdirect.h" || \
		{ echo "Run 'make toolchain' or set OSCAR64 and ATARI_INCLUDE." >&2; exit 1; }
	"$(PYTHON)" -B tools/scroll.py
	"$(OSCAR64)" $(FLAGS) -i="$(ATARI_INCLUDE)" -o=build/native.xex src/main.c
	"$(PYTHON)" -B tools/xex.py

toolchain emulator:
	sh tools/setup.sh $@

check: all
	PYTHONPATH=tools "$(PYTHON)" -B -m unittest discover -s tests -v

smoke: all
	PYTHONPATH=tools "$(PYTHON)" -B tests/smoke.py "$(LIBATARI800)"

release: check
	"$(PYTHON)" -B tools/package.py

clean:
	rm -rf build
