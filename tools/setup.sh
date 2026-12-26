#!/bin/sh
# Build the pinned dependencies locally. The game and the tests use separate targets.
set -eu
cd "$(dirname "$0")/.."
mkdir -p .tools

checkout() {
    dest=".tools/$1"
    if [ ! -e "$dest" ]; then
        git init -q "$dest"
    fi
    if [ ! -d "$dest/.git" ]; then
        echo "Expected a Git checkout in $dest" >&2
        exit 1
    fi
    if ! git -C "$dest" rev-parse --verify -q HEAD >/dev/null; then
        git -C "$dest" fetch --quiet --depth=1 "https://github.com/$2.git" "$3"
        git -C "$dest" checkout --quiet --detach FETCH_HEAD
    fi
    if [ "$(git -C "$dest" rev-parse HEAD)" != "$3" ] ||
       [ -n "$(git -C "$dest" status --porcelain --untracked-files=no)" ]; then
        echo "Expected a clean checkout of $2 at $3 in $dest." >&2
        echo "Move $dest aside and retry." >&2
        exit 1
    fi
}

toolchain() {
    checkout oscar64 drmortalwombat/oscar64 7841154a5b75bde6f9839e6e584ca3f7529019d7
    checkout atari arekbr/oscar64-atari-include d77a774063f4017b79e2c532607c129b775759e0
    cmake -S .tools/oscar64 -B .tools/build -DCMAKE_BUILD_TYPE=Release
    cmake --build .tools/build --config Release --parallel "$jobs"
    cmake --install .tools/build --config Release --prefix "$PWD/.tools/local"
}

emulator() {
    case "$(uname -s)" in
        Darwin) shared=-dynamiclib ;;
        Linux) shared=-shared ;;
        *) echo "Use a libatari800 5.2.0 build for your platform." >&2; exit 1 ;;
    esac
    checkout atari800 atari800/atari800 fefb7d4ae07d0662990ea4a26b0eecb407c7afaf
    work=$(mktemp -d .tools/emulator.XXXXXX)
    trap 'rm -rf "$work"' EXIT
    git -C .tools/atari800 archive HEAD > "$work/source.tar"
    (
        cd "$work"
        tar -xf source.tar
        autoreconf -fi
        CFLAGS="-O2 -fPIC" ./configure --target=libatari800
        # The 5.2.0 API calls this function without a prototype.
        echo 'int LIBATARI800_ReadConfig(char *, char *);' > src/read-config.h
        # Link objects directly so that both sound.o files reach the linker.
        cat >src/shared.mk <<'RULE'
shared: $(libatari800_a_OBJECTS)
	$(CC) $(SHARED) -o ../libatari800.so $^ $(LIBS)
RULE
        make -C src -j"$jobs" -f Makefile -f shared.mk \
            SHARED="$shared" CFLAGS="-O2 -fPIC -include read-config.h" shared
    )
    mv "$work/libatari800.so" .tools/libatari800.so
}

jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-4}
case "$1" in
    toolchain) toolchain ;;
    emulator) emulator ;;
    *) echo "Usage: sh tools/setup.sh toolchain|emulator" >&2; exit 2 ;;
esac
