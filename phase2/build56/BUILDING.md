# Build the 1.56.0 New 3DS preview

This checkout contains source and packaging instructions, not a ready-made CIA
or the game data. Use a separate engine build folder. These steps don't require
a mounted SD card.

## Why 1.56.0 exists

The 1.54.0 and 1.55.0 hardware logs show those CIAs were compiled from an
engine tree that still held the original Build 51 files, not the 1.52.0 copies
that Dot committed into `phase2/build51`. Two lines that every 1.52.0 binary
prints are missing from both logs (`SAM3DS ZIPINDEX` at boot and
`SAM3DS SAVE fsync` on the first save), and on the Sand Canyon load the
read-ahead ran with a 10 MB bracket that only the old Build 51
`ParallelPreload.cpp` can produce. 1.52.0 turns read-ahead off during a level
change, trims level 1 textures and lets big texture frames spill into linear
memory. Without that code, Sand Canyon ran out of heap.

`phase2/build56/Sources` therefore holds the whole port: every file of every
`build*/Sources` overlay, newest copy first, exactly what applying all
overlays in order produces, with the build number set to 56. Copying build56
over any engine tree, even an old one, puts the 1.52.0 load path back.
A fresh upstream checkout is still the right way to build.

## Requirements

- devkitPro with devkitARM, libctru, citro3d and the 3DS port libraries.
- CMake, Ninja, Python 3, Flex, Bison, m4, and a native C/C++ compiler for the
  host build tools.
- SDL2 `release-2.32.10`, cross-built for 3DS. Follow the
  [SDL2 build recipe](../../phase1/sdl2-build-recipe.md) and note the absolute
  install prefix containing `lib/libSDL2.a` and `lib/libSDL2main.a`.
- Project_CTR makerom and a valid SMDH icon you have permission to use, if you
  want a CIA.

## Prepare and compile

From the root of this port repository, start with the pinned upstream
engine commit in a NEW folder. Don't reuse an engine tree from an earlier
build: files from old overlays stay behind in it.

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH"
export SDL2_3DS_PREFIX=/absolute/path/to/SDL2-3ds-install

port="$PWD"
engine="$(mktemp -d)/serious-engine-qa56"
git clone https://github.com/fgsfdsfgs/Serious-Engine.git "$engine"
git -C "$engine" checkout --detach 9caba3c5904cb53aafb18ea5db65ee0c53a83411
git -C "$engine" apply "$port/phase2/fgs-working-tree.patch"

# build56/Sources is the complete overlay set, so one copy is enough.
cp -a "$port/phase2/build56/Sources/." "$engine/Sources/"
# The overlay stores this generated-archive helper as a regular file.
chmod +x "$engine/Sources/cmake/sam3ds-prefix-combined.sh"
cp "$DEVKITPRO/portlibs/3ds/include/ogg/config_types.h" \
  "$engine/Sources/External/libogg/include/ogg/config_types.h"

# ECC generates entity sources and must run on the build computer.
cmake -S "$engine/Sources/Ecc" -B "$engine/build-host-ecc" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build "$engine/build-host-ecc" --target ecc

export CPATH="$DEVKITPRO/portlibs/3ds/include${CPATH:+:$CPATH}"
cmake -S "$engine/Sources" -B "$engine/build-n3ds" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$port/phase1/platform3ds/devkitarm-3ds-toolchain.cmake" \
  -DDEVKITPRO="$DEVKITPRO" -DDEVKITARM="$DEVKITARM" \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DTFE=ON \
  -DUSE_SYSTEM_SDL2=OFF -DUSE_SYSTEM_ZLIB=OFF -DUSE_ASM=OFF -DUSE_TREMOR=ON \
  -DECC="$engine/build-host-ecc/ecc" \
  -DSAM3DS_SDL2_PREFIX="$SDL2_3DS_PREFIX"
cmake --build "$engine/build-n3ds" --target ssam
```

The overlay loop in the 1.52.0 to 1.55.0 BUILDING files lost its closing
`$'` and `| sort -V)` on one line, so the block above it can't be pasted as
written. If you still want to apply the overlays one by one, use:

```bash
for phase in phase1 phase2; do
  while IFS= read -r overlay; do
    cp -a "$overlay/." "$engine/Sources/"
  done < <(find "$port/$phase" -mindepth 2 -maxdepth 2 -type d -name Sources |
           grep -E '/build[0-9]+/Sources$' | sort -V)
done
```

It gives the same tree as the single build56 copy.

## Check the ELF before packaging

```bash
for s in "SAM3DS ZIPINDEX entries=" \
         "SAM3DS PARLOAD readahead=off reason=level-transition" \
         "SAM3DS LEVELTEX brush trim" "SAM3DS SAVE fsync"; do
  strings "$engine/build-n3ds/ssam-tfe" | grep -qF "$s" && echo "ok   $s" || echo "MISSING $s"
done
```

All four must say ok. A MISSING line means the tree is stale: start again from
a fresh clone. The packaging script below makes the same check and refuses
to build a CIA from a stale ELF.

## Package and install

The engine emits `build-n3ds/ssam-tfe`. To package the application without
retail data:

```sh
MAKEROM=/absolute/path/to/makerom \
  bash "$port/phase2/build56/packaging/build-dot-qa-cia.sh" \
  "$engine/build-n3ds/ssam-tfe" /absolute/path/to/icon.smdh "$port/out-n3ds"
```

If you package with your own makerom command instead, run the ELF check above
first and use `-ver 1920` (1.56.0).

The expected output name and identity are listed on the
[1.56.0 test card](../../builds/test-card-build56.md).
Keep generated installers and game data out of the repository. To set up your
own game data or update an existing card, follow the [install guide](INSTALLING.md).
