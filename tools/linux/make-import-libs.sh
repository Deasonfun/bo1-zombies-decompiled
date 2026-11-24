#!/bin/bash
# Build mingw import libraries from 32-bit Windows DLLs, so the engine can link against the real
# implementations (Wine supplies them at runtime) instead of needing MSVC .lib files.
#
#   ./tools/linux/make-import-libs.sh <outdir> <libname> <dll> [alias...]
#
# e.g. ./tools/linux/make-import-libs.sh compat/lib steam_api steam_api.dll
#      ./tools/linux/make-import-libs.sh compat/lib xaudio2_8 xaudio2_8.dll XAudio2Create@12=XAudio2Create
set -euo pipefail
OUT=${1:?outdir}; LIB=${2:?libname}; DLL=${3:?dll}; shift 3
ALIASES=("$@")
mkdir -p "$OUT"

names=$(python3 - "$DLL" <<'PY'
import struct, sys
d=open(sys.argv[1],'rb').read()
e=struct.unpack_from('<I',d,0x3C)[0]
coff=e+4
nsec=struct.unpack_from('<H',d,coff+2)[0]
optsz=struct.unpack_from('<H',d,coff+16)[0]
opt=coff+20
magic=struct.unpack_from('<H',d,opt)[0]
dd=opt+(96 if magic==0x10b else 112)
exp_rva,_=struct.unpack_from('<II',d,dd)
sec=opt+optsz
def off(rva):
    for i in range(nsec):
        o=sec+i*40
        va=struct.unpack_from('<I',d,o+12)[0]; vs=struct.unpack_from('<I',d,o+8)[0]; pr=struct.unpack_from('<I',d,o+20)[0]
        if va<=rva<va+max(vs,1): return rva-va+pr
    return None
eo=off(exp_rva)
n=struct.unpack_from('<I',d,eo+24)[0]
nr=struct.unpack_from('<I',d,eo+32)[0]
no=off(nr)
for i in range(n):
    r=struct.unpack_from('<I',d,no+i*4)[0]; o=off(r)
    print(d[o:d.index(b'\0',o)].decode('ascii','ignore'))
PY
)

def="$OUT/$LIB.def"
{ echo "LIBRARY $LIB.dll"; echo "EXPORTS"; echo "$names"; } > "$def"
if [ ${#ALIASES[@]} -gt 0 ]; then
    for a in "${ALIASES[@]}"; do echo "$a" >> "$def"; done
fi
i686-w64-mingw32-dlltool -d "$def" -l "$OUT/lib$LIB.a" -D "$LIB.dll" -k
echo "wrote $OUT/lib$LIB.a ($(echo "$names" | wc -l) exports)"
