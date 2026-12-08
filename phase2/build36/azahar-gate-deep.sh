#!/usr/bin/env bash
# azahar-gate.sh — B30 DEEP variant (game-on + unattended in-world wait): boot the SHIPPED combined
# binary four ways and collect evidence.
#   --mode tfe : both data sets present, pick TFE at the selector (A)
#   --mode tse : both data sets present, pick TSE (D-down, then A)
#   --mode auto: TSE data only, no input -- auto-detect must boot TSE
#   --mode load: both present, pick TFE, then New Game -> difficulty ->
#                full Hatshepsut load through the parallel pipeline;
#                polls the engine log for "game on", then probes the
#                intro-watch skip / scripted NETRICSA drain and (if
#                the computer opens) the polled B exit.
#   --mode tseload: both present, pick TSE, then New Game -> difficulty
#                -> "In the last episode" load; polls the TSE engine
#                log for "game on". This is the class-76 gate: the
#                LIBRES lines must show Entities->EntitiesMP and
#                Game->GameMP under flavour=tse, and the load must
#                pass entity-class resolution (to game-on, or as far
#                as the emulator heap allows with the resolution
#                lines proving the routing).
#   --mode tsenew: B24 class-77 gate -- same driving as tseload,
#                but the poll target is FIRST TICK ("S5 first-tick"
#                stage line), one step PAST game-on: B23's gate
#                stopped at game-on and the TSE session-start
#                destroy crash (dump 35) sat one step beyond it.
#                Success also requires the B24 FILTER lines and
#                zero CLASS77 null-dispatch lines in the TSE log.
# The selector is driven with xctl XTEST keys (Azahar profile:
# A button = keysym "a", D-pad down = keysym "g").
set -uo pipefail

SAM_ROOT="$HOME/workspace/sam-3ds-port"
B28="$SAM_ROOT/phase2/build36"
AZAHAR_SH="$HOME/workspace/toolchain/azahar/azahar.sh"
AZAHAR_BIN="$HOME/workspace/toolchain/azahar/2127.0.1/squashfs-root/usr/bin/azahar"
GLSHIM="$HOME/workspace/toolchain/azahar/glshim"
XCTL="$HOME/workspace/toolchain/azahar/xctl"
ROM="$SAM_ROOT/builds/sam3ds-BUILD36-178.3dsx"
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

# SAM3DS B31 gate: witness config -- stream to the host receiver.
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
    if [ "$MODE" = "tse" ] || [ "$MODE" = "tseload" ] || [ "$MODE" = "tsenew" ]; then
      # Wait until the selector is actually polling (detect line is
      # written just before the UI loop), then give it time to be
      # on screen before the D-down edge -- an edge sent during
      # frontend init is consumed by the boot loop, not the UI.
      for w in $(seq 1 12); do
        grep -q "SELECT detect" "$SDMC/sam3ds/boot.log" 2>/dev/null && break
        sleep 5
      done
      sleep 10
      # TAP, never a long hold: X autorepeat re-fires the key
      # during a hold, and every repeat toggles the highlight
      # again -- a held D-down is a coin flip (two gate runs lost
      # it). B23: the tap is 200 ms, not 60 -- on a contended host
      # at ~5-10% emulation speed a 60 ms wall tap can fall
      # entirely between the selector's HID polls (two of three
      # B23 TSE picks were lost that way); 200 ms stays under the
      # autorepeat delay, so still exactly one edge.
      "$XCTL" key "$DISPLAY" "$WID" "g" 200 || true   # D-pad down -> highlight TSE
      sleep 8
      shot "$EVID/shot-2-highlight-tse.png"
    fi
    "$XCTL" key "$DISPLAY" "$WID" "a" 800 || true     # A -> boot highlighted game
    # Emulation on a contended host can run at <10% speed, and a
    # short keypress can fall between the selector's HID polls.
    # Retry A until the boot log records the choice (max ~48 s).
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
fi

sleep 80
shot "$EVID/shot-3-menu.png"

if [ "$MODE" = "load" ] || [ "$MODE" = "tseload" ] || [ "$MODE" = "tsenew" ]; then
  if [ "$MODE" = "tseload" ] || [ "$MODE" = "tsenew" ]; then
    ENGLOG="$SDMC/sam3ds-tse/build36.log"
  else
    ENGLOG="$SDMC/sam3ds/build36.log"
  fi
  # Patient, log-driven driving: emulation on a contended host can
  # run at ~10% speed, so fixed sleeps undershoot everything. Poll
  # the engine log; send A (New Game, then difficulty) spaced out
  # until the load starts; then poll for game-on up to ~25 min.
  POLLTARGET="LOAD state done / game on"
  if [ "$MODE" = "tsenew" ]; then POLLTARGET="S5 first-tick"; fi
  echo "== load: polling for '$POLLTARGET' (A presses spaced, up to 1500 s)"
  GAMEON=0
  for i in $(seq 1 100); do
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
    if [ $((i % 8)) -eq 0 ]; then shot "$EVID/shot-load-$i.png"; fi
  done
  shot "$EVID/shot-5-inworld.png"
  # SAM3DS B30 deep leg: after game-on, let the intro cinematic and
  # the first view play UNATTENDED (no skip press) for up to
  # DEEPWAIT seconds, polling the engine log -- this is the window
  # in which static textures read during the cinematic enqueue,
  # the prep worker prepares them, and their first binds in the
  # first-view walk can consume prepared buffers (PREP hits) and
  # fire DEEPCHK on the prepared path.
  DEEPWAIT="${DEEPWAIT:-780}"
  echo "== deep: game-on seen; waiting ${DEEPWAIT}s unattended"
  for w in $(seq 1 $((DEEPWAIT/15))); do
    sleep 15
    if [ -f "$ENGLOG" ]; then
      echo "== deep t+$((w*15))s: $(grep 'B30 PREP' "$ENGLOG" | tail -1)"
    fi
    if [ $((w % 8)) -eq 0 ]; then shot "$EVID/shot-deep-$w.png"; fi
  done
  shot "$EVID/shot-6-deep-end.png"
fi

for p in $(azahar_pids); do kill -9 "$p" 2>/dev/null || true; done
kill -9 "$AZPID" 2>/dev/null || true
sleep 2

cp -f "$SDMC"/sam3ds/boot.log "$EVID/boot.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/build36.log "$EVID/engine-tfe.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds-tse/build36.log "$EVID/engine-tse.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/build36-witness.log "$EVID/witness-tfe.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds-tse/build36-witness.log "$EVID/witness-tse.log" 2>/dev/null || true
cp -f "$SDMC"/sam3ds/lastgame.ini "$EVID/lastgame.ini" 2>/dev/null || true
cp -f "$USERDIR/log/azahar_log.txt" "$EVID/" 2>/dev/null || true
echo "== evidence: $EVID"
ls -la "$EVID"
for l in "$EVID"/engine-tfe.log "$EVID"/engine-tse.log; do
  [ -f "$l" ] && { echo "--- $l (key lines)"; grep -E "Loading game library|Reading levels|LIBRES|SAM3DS B21 SCAN|PARLOAD|LOADTIMER|LOADSTATE|readahead|FREEGUARD|game on|SKIP|DISARM|INVOKE|FRONTEND|netricsa|first time|Cannot|unknown lib|Fatal|FILTER|CLASS77|WATCHDOG|DEEPCHK|TEXARM|S5" "$l" | head -16; }
done
