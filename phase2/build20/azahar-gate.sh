#!/usr/bin/env bash
# azahar-gate.sh — Build 20 Azahar gate: boot the SHIPPED combined
# binary three ways and collect evidence.
#   --mode tfe : both data sets present, pick TFE at the selector (A)
#   --mode tse : both data sets present, pick TSE (D-down, then A)
#   --mode auto: TSE data only, no input -- auto-detect must boot TSE
# The selector is driven with xctl XTEST keys (Azahar profile:
# A button = keysym "a", D-pad down = keysym "g").
set -uo pipefail

SAM_ROOT="$HOME/workspace/sam-3ds-port"
B20="$SAM_ROOT/phase2/build20"
AZAHAR_SH="$HOME/workspace/toolchain/azahar/azahar.sh"
AZAHAR_BIN="$HOME/workspace/toolchain/azahar/2127.0.1/squashfs-root/usr/bin/azahar"
GLSHIM="$HOME/workspace/toolchain/azahar/glshim"
XCTL="$HOME/workspace/toolchain/azahar/xctl"
ROM="$SAM_ROOT/builds/sam3ds-BUILD20-COMBINED-178.3dsx"
MODE=""
OUT=""
DISPLAY_NUM=99

while [ $# -gt 0 ]; do
  case "$1" in
    --mode) MODE="$2"; shift 2;;
    --out)  OUT="$2"; shift 2;;
    --display) DISPLAY_NUM="$2"; shift 2;;
    *) echo "unknown arg: $1" >&2; exit 2;;
  esac
done
[ -n "$MODE" ] && [ -n "$OUT" ] || { echo "need --mode and --out" >&2; exit 2; }
[ -f "$ROM" ] || { echo "ROM missing: $ROM (package first)" >&2; exit 2; }

USERDIR="$OUT/user"
SDMC="$USERDIR/sdmc"
EVID="$OUT/evidence-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$USERDIR/config" "$USERDIR/nand" "$USERDIR/log" "$SDMC/3ds" "$EVID"
mkdir -p "$SDMC/sam3ds-tse/data/Scripts" "$SDMC/sam3ds-tse/data/Controls"

if [ ! -f "$USERDIR/config/qt-config.ini" ]; then
  cp "$HOME/user/config/qt-config.ini" "$USERDIR/config/qt-config.ini"
fi
sed -i "s|^sdmc_directory=.*|sdmc_directory=$SDMC/|; s|^nand_directory=.*|nand_directory=$USERDIR/nand/|" \
  "$USERDIR/config/qt-config.ini"

# --- TSE data root (always present) ---------------------------------------
for f in "$HOME/workspace/user-data/sam-tse"/*.gro; do ln -sf "$f" "$SDMC/sam3ds-tse/data/"; done
cp -f "$SAM_ROOT/phase2/advance/tse/sd-drop/Scripts/PersistentSymbols.ini" \
      "$SDMC/sam3ds-tse/data/Scripts/PersistentSymbols.ini"
cp -f "$SAM_ROOT/builds/sd-controls/Controls0.ctl" \
      "$SDMC/sam3ds-tse/data/Controls/Controls0.ctl" 2>/dev/null || true

# --- TFE data root (both-set modes) ----------------------------------------
if [ "$MODE" != "auto" ]; then
  mkdir -p "$SDMC/sam3ds/data/Scripts" "$SDMC/sam3ds/data/Controls" "$SDMC/sam3ds/data/Levels"
  for f in "$HOME/workspace/user-data/sam-tfe"/*.gro; do ln -sf "$f" "$SDMC/sam3ds/data/"; done
  for f in "$HOME/workspace/user-data/sam-tfe/Levels"/*.wld "$HOME/workspace/user-data/sam-tfe/Levels"/*.tex "$HOME/workspace/user-data/sam-tfe/Levels"/*.vis; do
    [ -f "$f" ] && ln -sf "$f" "$SDMC/sam3ds/data/Levels/"
  done
  cp -f "$SAM_ROOT/builds/build1-sd/sam3ds/data/Scripts/PersistentSymbols.ini" \
        "$SDMC/sam3ds/data/Scripts/PersistentSymbols.ini"
  cp -f "$SAM_ROOT/builds/sd-controls/Controls0.ctl" \
        "$SDMC/sam3ds/data/Controls/Controls0.ctl" 2>/dev/null || true
fi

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

echo "== launching Azahar: $ROM (mode=$MODE)"
(cd "$OUT" && "$AZAHAR_SH" "$ROM" >"$EVID/azahar-stdout.log" 2>&1) &
AZPID=$!

shot() {
  ffmpeg -y -loglevel error -f x11grab -i :"$DISPLAY_NUM" -frames:v 1 "$1" 2>/dev/null || \
    echo "screenshot failed for $1" >&2
}

# wait for the selector (or, in auto mode, for the boot to proceed)
sleep 45
shot "$EVID/shot-1-selector.png"

if [ "$MODE" != "auto" ]; then
  export LD_LIBRARY_PATH="$HOME/workspace/toolchain/azahar/syslibs/usr/lib/x86_64-linux-gnu:$LD_LIBRARY_PATH"
  WID=$("$XCTL" list "$DISPLAY" 2>/dev/null | grep "Azahar 2" | head -1 | awk '{print $1}')
  [ -z "${WID:-}" ] && WID=$("$XCTL" list "$DISPLAY" 2>/dev/null | grep -i azahar | grep -v Selection | head -1 | awk '{print $1}')
  echo "== azahar window id: ${WID:-none}"
  if [ -n "${WID:-}" ]; then
    if [ "$MODE" = "tse" ]; then
      "$XCTL" key "$DISPLAY" "$WID" "g" 300 || true   # D-pad down -> highlight TSE
      sleep 2
      shot "$EVID/shot-2-highlight-tse.png"
    fi
    "$XCTL" key "$DISPLAY" "$WID" "a" 300 || true     # A -> boot highlighted game
  fi
fi

sleep 80
shot "$EVID/shot-3-menu.png"

for p in $(azahar_pids); do kill -9 "$p" 2>/dev/null || true; done
kill -9 "$AZPID" 2>/dev/null || true
sleep 2

cp -f "$SDMC"/sam3ds/boot.log "$EVID/boot.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/build20.log "$EVID/engine-tfe.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds-tse/build20.log "$EVID/engine-tse.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/lastgame.ini "$EVID/lastgame.ini" 2>/dev/null || true
cp -f "$USERDIR/log/azahar_log.txt" "$EVID/" 2>/dev/null || true
echo "== evidence: $EVID"
ls -la "$EVID"
for l in "$EVID"/engine-tfe.log "$EVID"/engine-tse.log; do
  [ -f "$l" ] && { echo "--- $l (key lines)"; grep -E "Loading game library|Reading levels|SAM3DS B20 SCAN|first time|Cannot|unknown lib|Fatal" "$l" | head -12; }
done
