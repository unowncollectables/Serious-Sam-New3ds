# Build the 1.52.0 New 3DS preview

This checkout contains source and packaging instructions, not a ready-made CIA
or the game data. Use a separate engine build folder. These steps don't require
a mounted SD card.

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
engine commit. Use a fresh standalone upstream checkout so applying the
port doesn't change an engine tree you already work in.

```bash
export DEVKITPRO=/opt/devkitpro
export DEVKITARM="$DEVKITPRO/devkitARM"
export PATH="$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH"
export SDL2_3DS_PREFIX=/absolute/path/to/SDL2-3ds-install

port="$PWD"
engine="$(mktemp -d)/serious-engine-qa52"
git clone https://github.com/fgsfdsfgs/Serious-Engine.git "$engine"
git -C "$engine" checkout --detach 9caba3c5904cb53aafb18ea5db65ee0c53a83411
git -C "$engine" apply "$port/phase2/fgs-working-tree.patch"
# The legacy build directories are incremental source overlays.
for phase in phase1 phase2; do
  while IFS= read -r overlay; do
    cp -a "$overlay/." "$engine/Sources/"
  done < <(find "$port/$phase" -mindepth 2 -maxdepth 2 -type d -name Sources |
           grep -E '/build[0-9]+/Sources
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

## Package and install

The engine emits `build-n3ds/ssam-tfe`. To package the application without
retail data:

```sh
MAKEROM=/absolute/path/to/makerom \
  bash "$port/phase2/build52/packaging/build-dot-qa-cia.sh" \
  "$engine/build-n3ds/ssam-tfe" /absolute/path/to/icon.smdh "$port/out-n3ds"
```

The expected output name and identity are listed on the
[1.52.0 test card](../../builds/test-card-dot-qa-1.52.0.md).
Keep generated installers and game data out of the repository. To set up your
own game data or update an existing card, follow the [install guide](INSTALLING.md).
 | sort -V)
done
# The overlay stores this generated-archive helper as a regular file.
chmod +x "$engine/Sources/cmake/sam3ds-prefix-combined.sh"
cp "$DEVKITPRO/portlibs/3ds/include/ogg/config_types.h" \
  "$engine/Sources/External/libogg/include/ogg/config_types.h"

# ECC generates entity sources and must run on the build computer.
cmake -S "$engine/Sources/Ecc" -B "$engine/build-host-ecc" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release
cmake --build "$engine/build-host-ecc" --target ecc

cmake -S "$engine/Sources" -B "$engine/build-n3ds" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$port/phase1/platform3ds/devkitarm-3ds-toolchain.cmake" \
  -DDEVKITPRO="$DEVKITPRO" -DDEVKITARM="$DEVKITARM" \
  -DCMAKE_BUILD_TYPE=Release -DTFE=ON \
  -DUSE_SYSTEM_SDL2=OFF -DUSE_SYSTEM_ZLIB=OFF -DUSE_ASM=OFF -DUSE_TREMOR=ON \
  -DECC="$engine/build-host-ecc/ecc" \
  -DSAM3DS_SDL2_PREFIX="$SDL2_3DS_PREFIX"
cmake --build "$engine/build-n3ds" --target ssam
```

## Package and install

The engine emits `build-n3ds/ssam-tfe`. To package the application without
retail data:

```sh
MAKEROM=/absolute/path/to/makerom \
  bash "$port/phase2/build52/packaging/build-dot-qa-cia.sh" \
  "$engine/build-n3ds/ssam-tfe" /absolute/path/to/icon.smdh "$port/out-n3ds"
```

The expected output name and identity are listed on the
[1.52.0 test card](../../builds/test-card-dot-qa-1.52.0.md).
Keep generated installers and game data out of the repository. To set up your
own game data or update an existing card, follow the [install guide](INSTALLING.md).
