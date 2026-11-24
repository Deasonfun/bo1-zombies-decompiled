#!/bin/bash
# Generate the case-insensitive header shims the decompiled code needs.
#
# The engine was written on Windows, so it includes <Windows.h>, <D3D9.h>, <Winsock2.h>, ... mingw ships
# lowercase names and Linux filesystems are case-sensitive, so those includes fail. This creates a directory
# of capitalised symlinks; point BO1_HEADER_SHIMS at it before configuring:
#
#   ./tools/linux/make-header-shims.sh /tmp/bo1-shims
#   export BO1_HEADER_SHIMS=/tmp/bo1-shims
set -euo pipefail
OUT=${1:-$HOME/.cache/bo1-header-shims}
MINGW_INC=${MINGW_INC:-/usr/share/mingw-w64/include}
mkdir -p "$OUT"
n=0
for f in "$MINGW_INC"/*.h; do
  base=$(basename "$f")
  cap="$(echo "${base:0:1}" | tr '[:lower:]' '[:upper:]')${base:1}"
  [ "$cap" = "$base" ] && continue
  ln -sf "$f" "$OUT/$cap"
  n=$((n+1))
done
echo "$n shims in $OUT"
