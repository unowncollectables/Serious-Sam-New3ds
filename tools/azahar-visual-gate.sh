#!/usr/bin/env bash
# azahar-visual-gate.sh — STANDING VISUAL GATE for Serious Sam builds.
#
# Nate's directive (Dec 7, 2026): no Sam build is delivered or called
# working until it works in PLAIN Azahar VISIBLY, on the real user
# path, with captured frames inspected — log counters alone never
# pass a build again. (B36's gate passed on "game on" log lines while
# hardware showed a broken menu: text lost to white bars, zero
# gameplay. This harness exists so that cannot recur.)
#
# What it does:
#   Boots the build's .3dsx in plain Azahar 2127.0.1 (Xvfb + glshim +
#   xctl XTEST input, same machinery as the log gates), drives the
#   REAL USER PATH — selector -> pick TFE -> menu -> New Game ->
#   difficulty -> Hatshepsut load -> in-game — and captures FRAMES
#   at every stage:
#     shot-1-selector.png      selector on screen
#     shot-2-menu-a.png        menu, first look
#     shot-3-menu-b.png        menu after ~60 s soak (stability)
#     shot-load-N.png          during the load (poll cadence)
#     shot-5-inworld-*.png     first in-game minutes, timed series
#     shot-6-after-skip.png    after the player's intro-skip press
#   plus copies of boot.log / buildNN.log / witness log.
#
# The frames are the evidence. The verdict is made by INSPECTING the
# frames against phase2/azahar-visual-gate.md — this script never
# prints PASS. It prints where the frames are.
#
# Usage:
#   azahar-visual-gate.sh --rom <build .3dsx> --build <NN> --out <dir>
#                         [--display N] [--load-timeout-sec S]
#   --rom     the build's .cia (PREFERRED, Build 43+) or .3dsx.
#             A .cia is installed into the run's emulated SD and its
#             installed NCCH content (.app) is booted, so Azahar applies
#             the exheader's memory mode -- the 178 MB New-3DS grant Nate's
#             console uses. A bare .3dsx has no exheader: Azahar's loader
#             falls back to MemoryMode::Dev1 (96 MB, legacy) -- see
#             azahar src/core/loader/loader.h LoadKernelMemoryMode -- and
#             libctru's auto heap split then gives ~32 MB linear instead
#             of ~75 MB. Textures fail to allocate and the world draws
#             flat. .3dsx frames are NOT evidence about in-world textures.
#   --build   build number, for the engine log name buildNN.log
#   --out     run dir; evidence lands in <out>/evidence-<timestamp>/
#
# Plain Azahar is the primary emulator. Lotus is fallback only; any
# anomaly seen only under lotus is harness-suspect, never evidence.
set -uo pipefail

SAM_ROOT="$HOME/workspace/sam-3ds-port"
AZAHAR_SH="$HOME/workspace/toolchain/azahar/azahar.sh"
AZAHAR_BIN="$HOME/workspace/toolchain/azahar/2127.0.1/squashfs-root/usr/bin/azahar"
GLSHIM="$HOME/workspace/toolchain/azahar/glshim"
XCTL="$HOME/workspace/toolchain/azahar/xctl"
ROM=""
BUILD=""
OUT=""
DISPLAY_NUM=97
LOAD_TIMEOUT=1500

while [ $# -gt 0 ]; do
  case "$1" in
    --rom) ROM="$2"; shift 2;;
    --build) BUILD="$2"; shift 2;;
    --out) OUT="$2"; shift 2;;
    --display) DISPLAY_NUM="$2"; shift 2;;
    --load-timeout-sec) LOAD_TIMEOUT="$2"; shift 2;;
    *) echo "unknown arg: $1" >&2; exit 2;;
  esac
done
[ -n "$ROM" ] && [ -n "$BUILD" ] && [ -n "$OUT" ] || { echo "need --rom, --build and --out" >&2; exit 2; }
[ -f "$ROM" ] || { echo "ROM missing: $ROM" >&2; exit 2; }

USERDIR="$OUT/user"
SDMC="$USERDIR/sdmc"
EVID="$OUT/evidence-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$USERDIR/config" "$USERDIR/nand" "$USERDIR/log" "$SDMC/3ds" "$EVID"
mkdir -p "$SDMC/sam3ds/data/Scripts" "$SDMC/sam3ds/data/Controls" "$SDMC/sam3ds/data/Levels"
mkdir -p "$SDMC/sam3ds-tse/data/Scripts" "$SDMC/sam3ds-tse/data/Controls"

if [ ! -f "$USERDIR/config/qt-config.ini" ]; then
  cp "$HOME/user/config/qt-config.ini" "$USERDIR/config/qt-config.ini"
fi
sed -i "s|^sdmc_directory=.*|sdmc_directory=$SDMC/|; s|^nand_directory=.*|nand_directory=$USERDIR/nand/|" \
  "$USERDIR/config/qt-config.ini"
# SAM3DS B43: New 3DS mode ON (needed for the 178 MB NewDev1 grant).
if grep -q '^is_new_3ds=' "$USERDIR/config/qt-config.ini"; then
  sed -i 's|^is_new_3ds=.*|is_new_3ds=true|; s|^is_new_3ds\\default=.*|is_new_3ds\\default=false|' "$USERDIR/config/qt-config.ini"
else
  printf '\n[System]\nis_new_3ds\\default=false\nis_new_3ds=true\n' >> "$USERDIR/config/qt-config.ini"
fi

# --- game data roots (Nate's own Steam data, symlinked; never copied
# --- into the repo, never shipped) -----------------------------------
for f in "$HOME/workspace/user-data/sam-tfe"/*.gro; do ln -sf "$f" "$SDMC/sam3ds/data/"; done
for f in "$HOME/workspace/user-data/sam-tfe/Levels"/*.wld "$HOME/workspace/user-data/sam-tfe/Levels"/*.tex "$HOME/workspace/user-data/sam-tfe/Levels"/*.vis; do
  [ -f "$f" ] && ln -sf "$f" "$SDMC/sam3ds/data/Levels/"
done
cp -f "$SAM_ROOT/builds/build1-sd/sam3ds/data/Scripts/PersistentSymbols.ini" \
      "$SDMC/sam3ds/data/Scripts/PersistentSymbols.ini"
cp -f "$SAM_ROOT/builds/sd-controls/Controls0.ctl" \
      "$SDMC/sam3ds/data/Controls/Controls0.ctl" 2>/dev/null || true
for f in "$HOME/workspace/user-data/sam-tse"/*.gro; do ln -sf "$f" "$SDMC/sam3ds-tse/data/"; done
cp -f "$SAM_ROOT/phase2/advance/tse/sd-drop/Scripts/PersistentSymbols.ini" \
      "$SDMC/sam3ds-tse/data/Scripts/PersistentSymbols.ini"
cp -f "$SAM_ROOT/builds/sd-controls/Controls0.ctl" \
      "$SDMC/sam3ds-tse/data/Controls/Controls0.ctl" 2>/dev/null || true

# Witness: stream to a host receiver if one is listening (optional).
printf "ip=127.0.0.1\nport=39731\n" > "$SDMC/sam3ds/witness.cfg"
printf "ip=127.0.0.1\nport=39731\n" > "$SDMC/sam3ds-tse/witness.cfg"

[ -f "$HOME/user/sdmc/3ds/dspfirm.cdc" ] && cp -n "$HOME/user/sdmc/3ds/dspfirm.cdc" "$SDMC/3ds/" 2>/dev/null

if ! xdpyinfo -display :"$DISPLAY_NUM" >/dev/null 2>&1 && ! [ -e /tmp/.X11-unix/X"$DISPLAY_NUM" ]; then
  Xvfb :"$DISPLAY_NUM" -screen 0 1280x1024x24 >"$EVID/xvfb.log" 2>&1 &
  sleep 2
fi
export DISPLAY=:"$DISPLAY_NUM"
export LD_LIBRARY_PATH="$GLSHIM${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

azahar_pids() {
  local p
  for p in $(pgrep -f "$AZAHAR_BIN" 2>/dev/null); do
    if [ "$(tr '\0' '\n' < "/proc/$p/cmdline" 2>/dev/null | sed -n 2p)" = "$ROM" ]; then
      echo "$p"
    fi
  done
  return 0
}
for p in $(azahar_pids); do kill -9 "$p" 2>/dev/null || true; done

# SAM3DS B43: CIA path -- install, then boot the installed content so
# the exheader memory mode applies (see the --rom note above).
case "$ROM" in
  *.cia)
    echo "== installing CIA into the run's emulated SD/NAND: $ROM"
    (cd "$OUT" && "$AZAHAR_SH" -i "$ROM" >"$EVID/azahar-install.log" 2>&1) || true
    APP=$(find "$USERDIR" -path '*053a1300/content/*.app' 2>/dev/null | head -1)
    if [ -z "$APP" ]; then
      echo "== CIA install produced no content .app -- see $EVID/azahar-install.log" >&2
      exit 3
    fi
    echo "== booting installed content (exheader memory mode): $APP"
    ROM="$APP"
    ;;
  *.3dsx)
    echo "== WARNING: .3dsx boot = 96 MB legacy memory mode; in-world texture frames are not evidence (see --rom note)"
    ;;
esac
echo "== visual gate: launching Azahar: $ROM (build $BUILD)"
(cd "$OUT" && "$AZAHAR_SH" "$ROM" >"$EVID/azahar-stdout.log" 2>&1) &
AZPID=$!

shot() {
  ffmpeg -y -loglevel error -f x11grab -i :"$DISPLAY_NUM" -frames:v 1 "$1" 2>/dev/null || \
    echo "screenshot failed for $1" >&2
}

# --- stage 1: selector -------------------------------------------------
sleep 45
shot "$EVID/shot-1-selector.png"

export LD_LIBRARY_PATH="$HOME/workspace/toolchain/azahar/syslibs/usr/lib/x86_64-linux-gnu:$LD_LIBRARY_PATH"
WID=$("$XCTL" list "$DISPLAY" 2>/dev/null | grep "Azahar 2" | head -1 | awk '{print $1}')
[ -z "${WID:-}" ] && WID=$("$XCTL" list "$DISPLAY" 2>/dev/null | grep -i azahar | grep -v Selection | head -1 | awk '{print $1}')
echo "== azahar window id: ${WID:-none}"
if [ -n "${WID:-}" ]; then
  "$XCTL" key "$DISPLAY" "$WID" "a" 800 || true   # A -> boot highlighted game (TFE)
  for try in 1 2 3 4; do
    sleep 12
    if grep -q "SELECT choice=" "$SDMC/sam3ds/boot.log" 2>/dev/null; then
      echo "== selector choice recorded (try $try)"
      break
    fi
    echo "== no choice yet; re-pressing A (try $try)"
    "$XCTL" key "$DISPLAY" "$WID" "a" 800 || true
  done
fi

# --- stage 2: menu (two frames, soak between) ---------------------------
sleep 80
shot "$EVID/shot-2-menu-a.png"
sleep 60
shot "$EVID/shot-3-menu-b.png"

# --- stage 3+4: New Game -> difficulty -> load -> in-game ---------------
ENGLOG="$SDMC/sam3ds/build${BUILD}.log"
POLLTARGET="LOAD state done / game on"
echo "== load: polling for '$POLLTARGET' (A presses spaced, up to ${LOAD_TIMEOUT} s)"
GAMEON=0
POLLS=$((LOAD_TIMEOUT / 15))
for i in $(seq 1 "$POLLS"); do
  sleep 15
  if [ -f "$ENGLOG" ] && grep -q "$POLLTARGET" "$ENGLOG"; then
    echo "== load: '$POLLTARGET' seen after ~$((i*15)) s of polling"
    GAMEON=1
    break
  fi
  case $i in
    4|8|12|16|20)
      if [ -n "${WID:-}" ]; then
        echo "== load: sending A (poll $i)"
        "$XCTL" key "$DISPLAY" "$WID" "a" 800 || true
      fi
      ;;
  esac
  if [ $((i % 4)) -eq 0 ]; then shot "$EVID/shot-load-$i.png"; fi
done
shot "$EVID/shot-5-inworld-0.png"

# --- stage 5: first in-game minutes — timed frame series ----------------
# Frames must CHANGE and show a textured world. Capture ~3 min wall
# (guest time is far less at emulation speed); the player skips the
# intro watch partway through, as a player would.
if [ "$GAMEON" = "1" ]; then
  for t in 20 40 60; do
    sleep 20
    shot "$EVID/shot-5-inworld-$t.png"
  done
  if [ -n "${WID:-}" ]; then
    "$XCTL" key "$DISPLAY" "$WID" "a" 800 || true   # A -> skip intro watch (or fire)
  fi
  sleep 5
  shot "$EVID/shot-6-after-skip.png"
  for t in 90 120 150; do
    sleep 30
    shot "$EVID/shot-5-inworld-$t.png"
  done
  if [ -f "$ENGLOG" ] && grep -q "STATE computer-on" "$ENGLOG"; then
    echo "== computer is on; probing B exit (player path)"
    "$XCTL" key "$DISPLAY" "$WID" "s" 800 || true   # B -> exit computer
    sleep 4
    shot "$EVID/shot-7-after-b.png"
  fi
else
  echo "== load: game-on NOT seen inside the timeout — frames above are the evidence of where it stopped"
fi

for p in $(azahar_pids); do kill -9 "$p" 2>/dev/null || true; done
kill -9 "$AZPID" 2>/dev/null || true
sleep 2

cp -f "$SDMC"/sam3ds/boot.log "$EVID/boot.log" 2>/dev/null || true
cp -f "$SDMC/sam3ds/build${BUILD}.log" "$EVID/engine-tfe.log" 2>/dev/null || true
cp -f "$SDMC/sam3ds-tse/build${BUILD}.log" "$EVID/engine-tse.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/build"${BUILD}"-witness.log "$EVID/witness-tfe.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/lastgame.ini "$EVID/lastgame.ini" 2>/dev/null || true
cp -f "$USERDIR/log/azahar_log.txt" "$EVID/" 2>/dev/null || true
echo "== evidence: $EVID"
ls -la "$EVID"
echo "== VISUAL GATE: frames captured. NO VERDICT from this script —"
echo "   inspect every frame against phase2/azahar-visual-gate.md."
