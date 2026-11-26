#!/usr/bin/env bash
# Desktop launcher for the BO1 Zombies Linux/MinGW port.
# Usage: ./play.sh [extra +set ... args]
#   BO1_RES=1280x720   window size (default)
#   BO1_POS="80 60"    window position (default)
set -euo pipefail

ROOT=/home/k/bo1-linux
RUN="$ROOT/mingw-run"
PREFIX="$ROOT/wineprefix"
EXE="$RUN/BO1Zombies.exe"
LOG="$ROOT/play.log"

RES="${BO1_RES:-1280x720}"
POS="${BO1_POS:-80 60}"
read -r POSX POSY <<<"$POS"

# Xwayland auth on GNOME/Wayland is per-session; find the live one if unset.
if [[ -z "${XAUTHORITY:-}" ]]; then
    for f in /run/user/1000/.mutter-Xwaylandauth.*; do
        [[ -e "$f" ]] && XAUTHORITY="$f"
    done
fi
export DISPLAY="${DISPLAY:-:0}"
export XAUTHORITY="${XAUTHORITY:-}"
export WINEPREFIX="$PREFIX"
export WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="d3d9=n;dxgi=n"

if pgrep -x BO1Zombies.exe >/dev/null; then
    echo "BO1 is already running (pid $(pgrep -x BO1Zombies.exe | head -1)); close it first." >&2
    exit 1
fi
[[ -x "$EXE" ]] || { echo "missing $EXE (run the build first)" >&2; exit 1; }

cd "$RUN"
exec wine "$EXE" \
    +set bo1_zombies 1 \
    +set logfile 2 \
    +set net_ip 127.0.0.1 \
    +set r_mode "$RES" \
    +set r_fullscreen 0 \
    +set r_borderless 0 \
    +set r_vsync 0 \
    +set r_displayRefresh "60 Hz" \
    +set vid_xpos "$POSX" \
    +set vid_ypos "$POSY" \
    "$@" \
    +devmap zombie_theater >"$LOG" 2>&1
