# SDL2 for ARM11 — build recipe (Phase 1, Wall 2)

Upstream SDL2 ships a Nintendo 3DS backend (video + audio over
libctru/citro3d, software rendering). devkitPro's portlibs only carries
SDL 1.2, so SDL2 is built from source once and linked statically.

Pinned: **libsdl-org/SDL release-2.32.10**.

```sh
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
export PATH=/opt/devkitpro/devkitARM/bin:/opt/devkitpro/tools/bin:$PATH

git clone --depth 1 --branch release-2.32.10 https://github.com/libsdl-org/SDL.git SDL2-src

cmake -S SDL2-src -B SDL2-build-3ds \
  -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/3DS.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=<workspace>/tools/SDL2-3ds-install \
  -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF

cmake --build SDL2-build-3ds -j2
cmake --install SDL2-build-3ds
# → tools/SDL2-3ds-install/{lib/libSDL2.a, lib/libSDL2main.a, include/SDL2/}
```

Notes:
- `/opt/devkitpro/cmake/3DS.cmake` is devkitPro's official toolchain file
  (SDL's docs/README-n3ds.md prescribes exactly this invocation).
- The engine links `libSDL2main.a` before `libSDL2.a`: SDL2main provides
  the n3ds `main()` that sets up libctru/romfs and calls the engine's
  `SDL_main`.
- Logs of the reference build: runs/sdl2-{configure,build,install}.log.
