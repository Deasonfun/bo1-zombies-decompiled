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


## 2026-11-24 — initialized Zombies / runtime checkpoint

This supersedes the early-startup notes above. Commits `ed25d09` (mode boot and SP-script selection),
`64901c7` (mark-mesh packing) and the following broad-phase fix are on `linux-mingw`.

### Initialization facts

Use `+set bo1_zombies 1`, as upstream `Play.bat` does. It loads SP `code_post_gfx` and `patch` after the
MP code zones so SP scripts win, and changes sound/boot registration. Do **not** use `zombiemode 1` as a
substitute: `Com_LoadLevelFastFiles` derives it from `zombie_*` map names on both server and client, before
`G_InitGame`/`GScr_LoadScripts`.

Zombies use `GScr_SP_LoadScripts`, `maps/_callbacksetup`, zombie animscripts and the map's own GSC. They do
not call `GScr_LoadGameTypeScript`. A previous MP callback fallback was the cause of the TDM
`_teamset_junglemarines.gsc → mpbody/ordnance_disposal_mp` dependency; that fallback and the associated
`common_mp` residency/pool expansions were removed. Do not skip missing far scripts: that corrupts the
script string table. The original SP-absent-wrapper deferral for `spawn`/`spawnfx`/`playloopedfx`/
`spawnvehicle`/`spawnturret` must remain enabled.

### Verified runtime milestones

Actual Wine runs under Xvfb reached Kino's first-person spawn room, round-start music and HUD hide-flag
transitions. The opt-in real-window test client followed normal paths and produced:

- connected playing client, health 100, starting points 500;
- a Quick Revive sting at 8300 and the normal cost-500 transition;
- six round-1 actors with walking and board-tearing animations;
- M1911 shots through the ordinary user-command path;
- a zombie death (`hp -4` in one reproducible test; `hp -31` under the debugger) with
  `ch_dazed_d_death` playing;
- kill/points feedback, score **100**, then further round-1 spawns.

Normal runtime flags for that harness:

```
DISPLAY=:99 WINEPREFIX=/home/k/bo1-linux/wineprefix WINEDEBUG=-all \
  wine BO1Zombies.exe \
  +set bo1_zombies 1 +set logfile 2 +set net_ip 127.0.0.1 \
  +set r_fullscreen 0 +set r_borderless 1 +set vid_xpos 0 +set vid_ypos 0 \
  +set bo1_testclient_realwindow 1 +set bo1_testclient 1 \
  +set bo1_testclient_fight 1 +set bo1_testclient_god 1 \
  +set bo1_testclient_watchkill 1 +devmap zombie_theater
```

Run from `/home/k/bo1-linux/mingw-run`. The harness is opt-in; normal play does not enable it. Logs are
`main/console_mp.log`. Watch-kill JPEGs land under the retail install's `main/screenshots/`. Work in this
run tree uses a `main` symlink into the user's Steam folder, so generated logs/screenshots land there too.

The projectile mark-mesh fix (`r_drawsurf.cpp`) now builds the packed value with named fields instead of
interleaved aliased `HIDWORD`/bitfield writes. Keep the original probe/prepass/sort assertions enabled.
`SF_MARK_MESH` is 0xC and `MTL_PREPASS_NONE` is 2 here (prepass's underlying bits begin at global bit 55;
packed bit 56 set means the enum value 2). A shorter controlled floor-fire repro using
`bo1_testclient_realwindow 1`, `bo1_testclient 1`, `bo1_testclient_passive 1`, god mode,
`bo1_testclient_goto -99.3,-1256,83.8`, `bo1_testclient_look -99.3,-1256,0` and
`bo1_testclient_press 0,4500,1000,350` reached level time 10650 with none of these assertion failures.

### Next fix / exact status

The first-kill pause crashed during ragdoll idle cleanup. `winedbg --gdb` resolved:

```
Ragdoll_EnterIdle
  → Ragdoll_RemoveBodyPhysics
    → Ragdoll_DestroyPhysObjs
      → destroy_broad_phase_info_list (phys_broad_phase.cpp:1907)
        → PMM_VALIDATE(ptr, 0x90, 0x10)
          → slot_pool::validate_slot: wrong owner
```

It was not a general memory exhaustion or allocator bug. `&v1[-1].m_gjk_geom` computes `list_bpi - 0x14`
under this ABI. The actual allocation's `m_data` begins 0x10 bytes before `list_bpi`. `destroy_broad_phase_info`
already used the correct typed `offsetof(T_internal, m_data)` conversion; the list destructor now uses it
too, plus compile-time size/offset guards. No allocator limits or ownership checks were changed/silenced.
Debugger proof is preserved at `/home/k/bo1-linux/physgdb1.log` (frames around line 9800).

**The follow-up full-kill test for this destructor fix is not verified yet.** It rebuilt cleanly and was
restarted, but was stopped during early initialization at level time 2850 when the user requested a pause.
The checkpoint log is `/home/k/bo1-linux/physfix1_checkpoint_console.log`. The next process should be
started only when there is time to follow past first-kill idle cleanup (normally around level time 24k
with the kill-watch enabled). Check:
1. no `phys_mem_new.cpp` owner mismatch;
2. death/watch-kill completes;
3. `bo1_fight` resumes, score/clip advance, later zombies spawn;
4. no further graphics/physics assert.

Also observed but not fixed: the normal HUD counters are still absent in settled gameplay, despite
`ammoCounterHide 0`, `miniscoreboardhide 0`, `cg_drawHUD 1`, and `hud_drawHUD 1`. Rendering and combat are
otherwise live. `cg_main_mp.cpp` initializes `cgameGlob->drawHud = 1`; `CG_ShouldDrawHud` also depends on
`CL_ShouldDisplayHud`. Follow the HUD-menu selection/registration and client connection sequence next;
do not paper over it by drawing invented stats. The existing `Sys_HeadlessNoteHud` is only a diagnostic
note, not a HUD implementation. Audio reverb remains bypassed by the older radverb workaround; this is
not a verified full audio fix.
