# Linux (mingw-w64) port — work in progress

Branch `linux-mingw`. Target: a **Windows PE built on Linux with mingw-w64**, to be run under Wine/Proton
with DXVK translating the engine's D3D9 calls. This is not a native Linux port (that is what T5Jool did, with
an SDL2 + Vulkan platform layer and a closed source tree).

## Done

- `CMakeLists.txt`: all MSVC-only flags (`/MT /MP /permissive /W3`, `/d1trimfile`, `/arch:IA32`) are behind
  `if(MSVC)`; a GCC branch adds `-include bo1_msvc_compat.h -fpermissive -w -std=gnu++20`.
- `compat/bo1_msvc_compat.h`: MSVC integer keywords (`__int8/__int16/__int32/__int64` + unsigned), plus
  no-op `__declspec` and `__forceinline`.
- `tools/linux/make-header-shims.sh`: generates capitalised symlinks for every mingw header, because the code
  includes `<Windows.h>`, `<D3D9.h>`, `<Winsock2.h>`… and Linux is case-sensitive. Export `BO1_HEADER_SHIMS`.
- Configures and builds with: `i686-w64-mingw32-g{cc,++}`, Ninja, `-DCMAKE_SYSTEM_NAME=Windows`,
  `-DDXSDK_DIR=/usr` (the DXSDK include dir is unused for headers mingw already has).

Error count trajectory: **23,003 → 10,422 → 6,417 → 1,383 → 1,550 → 33**, with **1,235 of ~1,250 objects
building**. The raw count stopped being the useful metric early: clearing a header blocker moves errors
downstream rather than deleting them. The raw count is no longer the useful metric: clearing a header blocker moves
errors downstream rather than deleting them (the sound DSP TUs now compile far enough to report their own).

- `compat/XAPOBase.h`: minimal `CXAPOBase` (refcounting, QueryInterface, permissive format negotiation,
  frame-count conversion) over mingw's `xapo.h`. Note mingw's `IXAPO::IsInputFormatSupported` returns
  `HRESULT`, not the SDK's `BOOL` — match it or you get "conflicting return type".
- Case aliases for `XAudio2.h`, `XAPOFX.h`, `X3DAudio.h`, `XInput.h`, `D3D9.h`…: mingw ships them lowercase.
- Enums holding `0xFFFFFFFF` need `: unsigned` (13 of them); GCC rejects an enumerator outside the
  underlying type, MSVC only warns.
- `const struct Foo { … }` definitions: strip the `const` (13 sites). Keep it on `const struct Foo *p;`.
- `<float.h>` force-included for `FLT_MAX`.

- `compat/bo1_msvc_compat.h`: `__intN` switched from typedefs to **macros**. The source writes
  `unsigned __int8 dx;` and `unsigned __int16 flags`; with a typedef GCC reads that as a redeclaration
  ("redeclaration of unsigned int Glyph::__int8"). As macros they collapse to `unsigned char` /
  `unsigned short`, which is what the original code meant. ~5,000 errors.
- compat header also force-includes `<stddef.h>` (offsetof for the layout asserts). `<cstddef>` breaks the
  C TUs, hence the C header.
- `-mms-bitfields` added to match MSVC bitfield packing (did not move the count on its own).

- `src/universal/assertive.h`: `iassert` is now variadic (`iassert(expression, ...)`). The decompiled call
  sites use the four-argument debug form `iassert(cond, "file", line, "expr")`, which a one-argument macro
  rejects; release builds expand it to nothing either way. That single change removed ~4,000 errors.

## Remaining walls, by size

| count | error | cause / plan |
|---|---|---|
| ~~3,012~~ | ~~`iassert` passed 4 arguments~~ | **fixed** — macro is variadic now |
| 1,080 | `expected ';' at end of member declaration` | unknown type in a member declaration — usually `__declspec`-wrapped or a decompiled pseudo-type |
| 990 | `expected ',' or '...' before 'flags'` | MSVC-only default-argument or `__intN` in signatures |
| 510 | `XAPOBase.h: No such file` | **DirectX SDK only** (XAudio2 XAPO). Needs the real header or the XAudio2 DSP path stubbed |
| 510 | `bo1_msvc_compat.h: No such file` | fixed by the in-tree `compat/` include dir (this branch) |
| 485 | `iassert was not declared` | follows from the macro rewrite |
| 416 | `'const' can only be specified for objects and functions` | MSVC-ism in decompiled declarations |
| ~30 | `__try/__except`, inline `__asm`, `naked` | 3 / 14 / 11 files; rewrite or `#ifdef` out for GCC |

## Known non-compiler blockers

- **D3DX9** (4 files): no open headers; mingw has no d3dx9. Options: stub the used functions, or link Wine's
  `d3dx9_36` and write minimal headers.
- **Bink / Steam**: `src/binklib`, `src/steam` ship MSVC import libraries; mingw can `gendef`+`dlltool` them
  from the DLLs, or the runtime paths can be stubbed for a first boot.
- **Runtime**: even when it links, the exe needs the Steam game files (`zone/`, `main/`) next to it and D3D9
  under Wine/Proton (DXVK). `setup.ps1` is PowerShell-only; the same copy can be done with `cp`.

## Build

```bash
export BO1_HEADER_SHIMS=$HOME/.cache/bo1-header-shims
./tools/linux/make-header-shims.sh "$BO1_HEADER_SHIMS"
cmake -S . -B build-mingw -G Ninja \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc \
  -DCMAKE_CXX_COMPILER=i686-w64-mingw32-g++ \
  -DDXSDK_DIR=/usr -DCMAKE_BUILD_TYPE=Release
ninja -C build-mingw -k 0 -j "$(nproc)"
```

## Runtime status (Wine)

Run recipe that gets the engine up: the exe plus symlinks to the retail data next to it —

```bash
mkdir -p run && cd run
cp ../build-mingw/BO1Zombies.exe .
for x in zone main players localization.txt cod.bmp binkw32.dll steam_api.dll; do ln -sfn "$GAME/$x" .; done
WINEPREFIX=... wine BO1Zombies.exe
```

`localization.txt` matters: `Win_InitLocalization()` opens it, and without it `Win_GetLanguage()`
asserts (`win_localize.cpp:140`) and `__debugbreak()`s at startup.

Progress observed (headless under Xvfb, llvmpipe):

1. Engine banner prints: `7.0.61 CL(794515) CODPCAB-V64 ... COD_T5_R MP build win-x86 Nov 5 2010`, `begin $init`,
   script channels registered, `Exec From Disk failed to open autoexec_dev_mp.cfg` (harmless).
2. First-run dialog `"Set Optimal Settings?"` is created — i.e. window creation and the UI path work.
3. Dismissing it gets further, then: `Unhandled division by zero at 00A3ACBB` →
   `Demo_SetTags(int, int*, bdTag*, demoMetaInfo*, fileShareSearchFileType) + 0x2ab`
   (theater / file-share tag code). That is the current wall.

Notes:
- Do **not** run the build with `ninja` alone after touching CMakeLists: `BO1_HEADER_SHIMS` is baked in at
  configure time, so a reconfigure without it exported bakes an empty include path and every
  `#include <Windows.h>` fails. Always `export BO1_HEADER_SHIMS=...` before `cmake`/`ninja`.
- `-Wl,-Map=BO1Zombies.map` is on, so a crash address (image base 0x400000) can be resolved with the map.
