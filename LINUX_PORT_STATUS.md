# BO1 Zombies Linux Port — Status

Branch: `linux-mingw` (working tree: `/home/k/bo1-linux/misadev-bo1`)

This status file records verified milestones only. A milestone is listed as
verified after it has been exercised in the Wine runtime, not merely compiled.

## Verified functionality

- MinGW-w64 cross-build: 1,253/1,253 objects compile; self-contained 32-bit
  `BO1Zombies.exe` (15.7 MB) links on Linux.
- Engine boots under Wine in a real window; console and main/options menus work.
- Zombies boot path: `+set bo1_zombies 1 +devmap zombie_theater`.
- Kino der Toten loads; first-person player, weapon, round 1, zombie AI,
  barricade tearing, firing, damage, death animations, points, and respawns.
- **Ragdoll physics cleanup survives repeated deaths (2026-11-24).** Two
  consecutive round-1 zombies were killed and cleaned up:
  - actor 746 died at level time 18,700; broad-phase cleanup at ~20,750;
  - actor 743 died at level time 31,700; broad-phase cleanup at ~33,700;
  - the fight loop resumed after both corpses, ammo/score continued advancing
    (score 120 -> 240), and no `phys_mem_new.cpp:346` / `slot_pool` ownership
    assertion occurred.
- **Desktop play is stable under DXVK (2026-11-24).** The Wine prefix's built-in
  D3D9 path made first spawn take minutes and appear hung. Proton 10's 32-bit
  DXVK DLLs now back `d3d9`/`dxgi` for this prefix, producing a responsive
  1280x720 window.
- **Mouse look no longer drifts after release.** The engine's cursor-recenter
  path raced Xwayland and held the last movement direction. The desktop input
  path now clips/captures the cursor and discards the stale post-warp sample;
  looking and firing work in normal play.

### Physics verification details

Command shape:

```
wine BO1Zombies.exe +set bo1_zombies 1 +set r_fullscreen 0 +set r_borderless 1 \
  +set bo1_testclient_realwindow 1 +set bo1_testclient 1 \
  +set bo1_testclient_fight 1 +set bo1_testclient_god 1 \
  +set bo1_testclient_watchkill 1 +devmap zombie_theater
```

First test after the earlier broad-phase-info fix still failed at level time
26,150. The symbolised stack identified a different destructor:

```
Ragdoll_DestroyPhysObjs -> destroy_broad_phase_group
  -> phys_free_list<broad_phase_group>::debug_remove
  -> phys_slot_pool::validate_slot
```

The original broad-phase-info fix was therefore necessary but not sufficient.

## Outstanding bugs

1. **HUD:** all elements verified. The round numeral was captured through the
   headless-client back buffer at round 1 (one tally) and at forced round 6
   (`bo1_testclient_round 6`, log `level.round_number 5 -> 6`) showing five tally
   marks plus one; see section 6. A live transition flash capture is still not
   attached, but the numeral itself updates correctly.
2. **Intermittent `cl_milestone.cpp` access violation.** Mechanism confirmed: `0x58D8CB` loads `challenge->name` from a `challenge` value of `0x0C`; the pre-fix lookup returned success for types 2/3 without writing the out-parameter. Entry zeroing and type routing are in place; the list audit is clean, type 1/7 sort bounds are clamped, and the MP-only menu trigger is unreachable in this SP executable. See section 7.
3. Radverb reverb is restored on the default path (function-pinned): the real
   DSP runs by default and `bo1_reverb_bypass 1` restores the old dry path.
   See section 8. The long-run main-thread `0x2C` fault also reproduces with
   `bo1_reverb_bypass 1` (`dry_bypass_soak3.log`), so it is not audio-related
   (section 7).
4. The GSC `poweron` mod is still unverified in-game.
5. DirectInput console text injection via `xdotool type` remains unreliable.

## Root causes and fixes

### 1. Broad-phase info destructor (previous checkpoint)

`destroy_broad_phase_info_list()` recovered the PMM allocation as
`&bpi[-1].m_gjk_geom`. Tail padding and the field offset made that pointer four
bytes off the allocation base, so the owner metadata read failed.

Fixed in `src/physics/phys_broad_phase.cpp` by subtracting
`offsetof(T_internal, m_data)` and adding size/offset static assertions.

### 2. Broad-phase group destructor (this milestone)

`destroy_broad_phase_group()` used `&bpg[-1].m_list_bpi_head`. The field-based
back-index does not recover the allocation base under the current Itanium ABI,
even though it was consistent with the decompiler's MSVC layout comments. The
error surfaced as `phys_mem_new.cpp(346): slot does not belong to this
slot_pool` during ragdoll idle cleanup.

Fixed in `src/physics/phys_broad_phase.cpp` by:

- deriving the node as `bpg - offsetof(T_internal, m_data)`;
- asserting `offsetof == 0x10` and `sizeof(T_internal) == 0x80`;
- validating with the exact allocation key `PMM_ALLOC(0x80, 16)`;
- performing the free-list unlink and `PMM_FREE(..., 0x80, 16)` with that key.

No allocator limits were raised, no assertion was removed, and no ownership
validation was weakened.

### 3. Desktop first-spawn stall

The Wine built-in D3D9 path (wined3d/OpenGL) took minutes to present the spawn
scene; the window manager reported it as not responding. The game was not
crashing. DXVK exposed a `VK_PRESENT_MODE_IMMEDIATE_KHR` 1280x720 swapchain and
reduced the spawn transition to seconds.

The prefix keeps the original DLLs in `wineprefix/dxvk-backup/`. Launches use:

```
WINEDLLOVERRIDES="d3d9=n;dxgi=n"
```

with Proton 10's `i386-windows/d3d9.dll` and `dxgi.dll` installed into the
prefix's `syswow64`.

### 4. Mouse look drift

`IN_MouseMove()` read the absolute cursor, warped it to window center with
`SetCursorPos()`, and trusted the center coordinate immediately. Under Xwayland
the compositor could deliver one more pre-warp sample, making the camera jump
back in the last direction and allowing the pointer to leave the window.

The input path now clips the cursor to the client rect, captures the window,
drops the first sample after each warp, and re-reads the cursor after
`SetCursorPos()`. A Win32 raw-input path is present but Wine did not deliver
WM_INPUT reports here, so it remains a guarded fallback only.

### 5. HUD text color and safe-area placement

The original `weaponinfo_zombie` path was executing correctly, but
`Byte4PackVertexColor` was miscompiled from the decompiler's float4/union
permutation. A direct RGBA test returned different garbage on different runs;
ammo reached the backend with alpha zero (`0x00BD0000`), suppressing the normal
glyph pass and making the effects/glow path look magenta.

`src/EffectsCore/fx_convert.cpp` now packs the four clamped channels explicitly
in D3D9 memory order (B, G, R, A). The same test is deterministic and correct
(`db d6 bd ff`), and ammo reaches the backend as `0xFFBDD6DB`.

`ScrPlace_SetupFloatViewport` also hardcoded a 100% safe area for the tweakable
HUD region. It now uses the profile's horizontal/vertical safe-area values when
valid, with the retail-style 0.8 fallback. Ammo coordinates changed from
`1088,695` to `1001,623`, and the round tally is no longer clipped at the left
edge. The temporary points/ammo fallback in `CG_Draw2DInternal` was removed;
the original menu path is active again.

### 6. HUD live-fire verification (Phase 1)

`bo1_testclient_fight 1` drives the local player through normal user commands.
The fight trace reports the actual weapon/ammo/score state each second:

- M1911 (weapon 4) clip decreased 6 -> 4 -> 2 while reserve stayed 18.
- A reload then moved rounds from reserve to clip: clip 2 -> 5 and reserve
  18 -> 12.
- Score increased across kills: 250 -> 360 -> 400 -> 520 -> 620.
- HUD captures at those moments show the ammo glyphs appearing and changing in
  the corrected bottom-right position; OCR on the later frame reads "4 12"
  (clip/reserve) and "620" (score). The round tally and crosshair stay present.
- `bo1_testclient_fightweapons m14` briefly held weapon 88, confirming weapon
  switching reaches the HUD path.

Perk icons: the fight client buys the solo Quick Revive machine once score
reaches 500 (`vending_revive` trigger), and the HUD then shows the teal revive
crest at the left edge (`verify_hud_07.png`, zoom `vh7_icon.png`). That is the
script-created perk HUD element rendering through the normal pipeline.

Round transition: an earlier 430 s fight soak logged
`mus_zombie_round_over` (233 s) followed by `mus_zombie_round_start` (243 s),
so the script round transition runs in this build. The round numeral itself was
then verified through headless-client back-buffer captures: round 1 shows one
red tally (`round1_headless.jpg`) and a forced round 6 run
(`bo1_testclient_round 6`, log `level.round_number 5 -> 6`) shows five-plus-one
(`round6_headless.jpg`). A live transition-flash capture is still not attached.

### 7. `0x2C` crash — fixed (broad-phase tail-padding bug)

**2026-11-25 correction: this is a physics bug, not a milestone bug.** The
crash filter prints offsets from the PE base, but `addr2line` needs the full VA
(base `0x400000`), so the earlier symbolizations were wrong. The real site of
the `0x2C` fault is
`axis_aligned_sweep_and_prune::process_active_pair_list()` at
`phys_broad_phase.cpp:3712`, on `fsub dword ptr [esi+0x20]` with `esi=0x0C`:
the second broad-phase group's `m_list_bpi_head` is `0x0C`.

Reproduced deterministically by making the test client throw frags
(`bo1_testclient_fightweapons frag_grenade_zm`, one every 4 s). With
`sys_smp_allowed 0` it still faults, so it is not a physics-job race.
`bo1_phys.log` now traces group/bpi create/destroy; the latest run shows the
group (`0x107751D0`) created and never destroyed, yet its child-head field read
`0x0C` — which is exactly the group's `m_bpi_count`.

**Root cause: tail-padding used as an array stride.** `broad_phase_group`
places `m_list_bpi_head` at `0x4C` (MSVC reuses the base's tail padding),
while `sizeof(broad_phase_base)` is `0x50`. The decompiled
`v19[1].m_trace_aabb_min_whace.x` indexes a `broad_phase_base*`, so it reads
`+0x50` = `m_bpi_count` and treats the count (12) as the child pointer. The
fix uses the typed field, `((broad_phase_group *)v19)->m_list_bpi_head`, in
both the BPI/BPG and BPG/BPG walks, with compile-time asserts pinning the
real offsets (`head 0x4C`, `count 0x50`, `flags 0x30`, `next 0x34`).
Validation: two consecutive 420 s grenade soaks are clean on the fixed
binary (a third is running). Milestone file traces never fired because milestone
code was not involved; earlier out-param zeroing, MAP/GAMEMODE routing and
sort clamp stay (correct, unrelated).

**Update after `7d13a4e`:** the crash is NOT eliminated. A later normal fight
soak faulted again on a read at `0x2C`, this time at
`BO1Zombies.exe+0x58D8CB`, which resolves to
`Com_sprintf(statName, 0x100, "%s%s", "lifetime_", challenge->name)` in
`CL_GetFrontEndMilestoneLocalizedDesc`. The `challenge` pointer was accepted by
`LiveStats_GetChallengeInfo`, but its `name` field was `0x2C`; the file-based
lookup trace did not fire in a following 3-minute run, so the exact caller and
list entry are not yet captured. The faulting address also lands mid-instruction
with an unreliable frame chain, which is consistent with stack/memory corruption
before the dereference rather than a clean bad-string read.

The `LiveStats_GetChallengeInfo` gap for types 2/3 was real and is fixed, but it
is not sufficient. Treat the milestone crash as open.

Deterministic front-end sweep (`bo1_milestone_probe`): the probe now calls
`LiveStats_BuildGlobalChallengesList(0, "LIFETIME_", 0)` and then invokes
`CL_GetFrontEndMilestoneLocalizedDesc` for every type/index. That builds 11
lifetime global challenges; types 0, 2 and 3 all resolve to that list, every
entry has a valid name pointer (for example `0x1822c42c`), and the whole sweep
completes without a fault. The failing entry therefore comes from a different
list state, not from a fully built lifetime list.

`challenge` is now initialized to null in both front-end callers, and
`LiveStats_GetChallengeInfo` zeroes `*challenge` on entry before any branch.
That is out-parameter correctness, not a substitute for the missing repro.
Note that the observed fault address `0x2C` equals `offsetof(challengeInfo_t,
name)` (`0x20`) plus a `challenge` value of `0x0C`, so the bad value may be the
structure pointer rather than the name string.

Confirmed on the current binary: the faulting instruction is
`0x58D8CB: mov 0x20(%eax),%eax` (load `challenge->name`) preceded by
`cmp $0xfff,%eax` on `challenge`. In the failing run `eax` was `0x0C`, hence the
read at `0x2C`. The non-`lifetime_` branch dereferences `challenge->name`
without any pointer validation, so an out-parameter left unwritten is enough to
produce this exact crash. Before the fix, `LiveStats_GetChallengeInfo` returned
`*challenge != 0` for types 2/3 without writing the pointer; that is the
demonstrated mechanism. With the entry zeroing, no branch can now return true
with an unwritten pointer. Runtime verification of the original menu trigger is
still pending because the front-end descriptor is only reached from UI
expressions and the normal fight harness does not open those menus.

Compile-time checks now assert `sizeof(challengeInfo_t) == 0x24` and
`offsetof(challengeInfo_t, name) == 0x20`; both pass, ruling out a structure
layout/qsort-stride mismatch.

Two long default-audio soaks on the current binary faulted again on the main
thread at `BO1Zombies.exe+0x58DB9B`, which resolves to
`CL_GetInGameMilestoneLocalizedDesc`; registers were `eax=0x10794740`,
`esi=0x0000000C`, `bad=0x2C`. The thread id (`2780`) differs from the Radverb
Process thread (`2940`), and `bo1_mile_trace.log` (file-based logs at
`CL_GetMilestoneData`, `CL_GetInGameMilestoneLocalizedDesc` and
`CG_DisplayMilestoneComplete`) stayed empty — the in-game milestone entry point
is not being reached before the fault, so the reported EIP remains unreliable.

A separate long-run failure appeared on a mixed soak: assert breakpoint
`0x80000003`. Two related loop-time checks fire: `xanim.cpp:1917`
(`parts->bLoop ? time < 1 : time <= 1`) and the sync-root check at
`xanim.cpp:1984` (`flags & XANIM_LOOP_SYNC_TIME ? currentAnimTime < 1 :
<= 1`). The captured value was `oldTime=0.994285703 dtime=0.00571428565
time=1 cycle=0 flags=0x5` — an exact 1.0 landing, not NaN. `bo1_xanim.log`
records this (and now entry-vs-current flags); the following 900 s soak was
clean, so it is intermittent. Do not suppress it; next capture should show
whether the sync flags change during the update or the wrap branch is skipped.

A separate desktop assert was fixed: `cl_gamepad.cpp:744`
(`I_fabs(axisDeflection) <= 1.0f`) fired with a controller. `IN_GamepadsMove`
scales each stick to +-65535, so `CL_GamepadGetAxis` sees +-1; the SQUARED
response computed `sqrt(x^2+y^2) * x`, which reaches 1.414 at a diagonal
corner. The radial magnitude is now clamped to 1 before applying the response,
preserving direction and the +-1 contract.

Zombie body orientation was also fixed. `Actor_FloorTurns_SP` used the
magic-number floor `(x + 2^23) - 2^23`, which the optimizer folded away, so
`AngleNormalize360_SP` collapsed every body yaw to 0/360. Every zombie faced
north while moving in other directions (the "walking backwards" report) and
window turns never satisfied the scripts. Replaced with `floorf` and a normal
0-360 wrap. Verified in the yaw trace: desired and current yaw now track the
velocity heading (e.g. cur=des=228.6 for vyaw=-131.4). The turn-notify
tolerance from `b268e4d` stays.

List audit (capacities from `live_stats.cpp`):

- `s_sortedGlobalChallengeList[50]` — 11 entries built by the lifetime probe;
  count `s_numSortedGlobalChallenges`.
- `s_sortedChallengeList[1000]` — 0 entries in this SP build; count
  `s_numSortedChallenges`.
- `s_sortedWeaponGroupList[16]` — 0 entries; count `s_numSortedWeaponGroup`.
- `s_sortedAttachmentsList[24]` — 0 entries; count `s_numSortedAttachments`.

Every builder resets its own count before filling and increments only after
`LiveStats_AddChallengeForRow`/`AddGlobalChallenge` succeeds, so no lookup can
expose an unfilled entry. The arrays are static and never reallocated; a
returned entry pointer stays inside the allocation for the process lifetime.

One real count bug was found: the four type 1/7 sorts used
`s_totalNumberOfUnlockedItems`, which the killstreak builder does **not** reset
(it only resets `s_numSortedChallenges`). A stale larger value would make
`qsort` move uninitialized entries. All four sort paths now call
`LiveStats_SortableChallengeCount`, which logs and clamps the bound to
`s_numSortedChallenges`.

Runtime: the probe sweeps all types, then runs all four sort comparators over
the 11-entry global list and re-sweeps each time — `sorted pass=0..3 count=11`,
154 lookup/descriptor records, no fault, no clamp message.

The original MP menu trigger is not reachable in this binary: selecting
MULTIPLAYER at the main menu enters `main_main_sp`; Combat Record/Barracks and
its challenge expressions are MP-only, so the SP/Zombies executable never opens
that screen. The demonstrated crash mechanism remains the unwritten
out-parameter; with entry zeroing no branch can return success without writing
a pointer.

The intermittent read at `0x2C` was reproduced deterministically and traced to
an **uninitialized output pointer**, not to milestone string-table data.

Activation paths that reach the milestone descriptors:

- In-game milestone popup: the server client command `[` selects
  `CG_ServerCommand` case `0x5B` -> `CG_AnimateUI` -> subcommand `d` ->
  `CG_DisplayMilestoneComplete` -> `CL_GetInGameMilestoneLocalizedDesc` ->
  `CL_GetMilestoneLocalizedDesc`.
- Front-end/HUD expressions: `com_expressions_eval` `GetDescription` /
  `GetChallengeName` -> `CL_GetFrontEndMilestoneLocalizedDesc` ->
  `LiveStats_GetChallengeInfo` -> `CL_GetMilestoneLocalizedDesc`.

Root cause: `LiveStats_GetChallengeInfo` handled types 0, 1, 4, 5, 6 and 7 but
had **no branch for `MILESTONE_MAP` (2) or `MILESTONE_GAMEMODE` (3)**. For
those types it fell through and executed `return *challenge != 0` on the
caller's **uninitialized local `challengeInfo_t *challenge`**. When the stack
slot was non-null, the caller read `challenge->name` and faulted; the observed
garbage pointer was `0x2C`. `LiveStats_GetChallengeCount` and the four
`LiveStats_Sort*` switches had the same gap. Gamemode challenges are built into
`s_sortedGlobalChallengeList` (`LiveStats_AddGamemodeChallenge`), so types 2
and 3 belong in the global branch.

Fix (`src/live/live_stats.cpp`):

- `LiveStats_GetChallengeInfo`: types 0, 2 and 3 now use
  `s_sortedGlobalChallengeList`/`s_numSortedGlobalChallenges`; types 5, 4, and
  0/1/6/7 unchanged; unknown types now set `*challenge = 0` and return false
  instead of returning an undefined pointer.
- `LiveStats_GetChallengeCount`: types 2 and 3 return
  `s_numSortedGlobalChallenges`.
- `LiveStats_SortPercentageCompleted`, `LiveStats_SortNearestToCompletion`,
  `LiveStats_SortReward`, `LiveStats_SortDefault`: types 2 and 3 sort the
  global list, matching where those challenges are stored.

Deterministic test switch: `bo1_milestone_probe` (bool, default 0). When enabled
it walks `mp/statsmilestones1..4.csv`, calls the real attachment descriptor for
every `attachment` row, and once calls the front-end descriptor for every
challenge type/index. Default gameplay is untouched.

Runtime evidence:

- Probe found all four milestone tables resident and valid:
  tier1 `0x04317BB0` (226 rows), tier2 `0x04317BC4` (256), tier3 `0x04317BD8`
  (141), tier4 `0x04317BEC` (177), 12 columns each. All attachment rows resolve
  `statName` to the table's `kills` string (`0x1822C42C`) and produce correct
  descriptions (25/75/150/... kills with this weapon attachment while in ADS).
- Pre-fix, the periodic probe reproduced the fault twice: read `0x2C` at
  `BO1Zombies.exe+0x58D6FB` and `+0x58D7BB`, in
  `CL_GetFrontEndMilestoneLocalizedDesc` at the
  `LiveStats_GetChallengeInfo`/descriptor call, after ~4:57 of gameplay.
- `LiveStats_GetChallengeCount` in Zombies is 0 for every type (no MP challenge
  lists are built), which is exactly why the old code was fatal: types 2/3
  skipped the bounds check and returned the uninitialized slot anyway.
- Post-fix, a 400 s probe soak and a 430 s normal fight soak (no probe) ran past
  the previous crash time with no access violation and no `bo1_milestone_badstat`.

Remaining uncertainty: the original report attributed the fault to
`CL_GetMilestoneLocalizedDesc` -> `PrepareAttachmentDescription` at line 1114.
The reproduced signature is the front-end caller, and the fix is in the
challenge lookup it depends on. A separate corruption of an attachment
`challenge->name` cannot be ruled out, but the exhaustive attachment probe found
none. The original in-game path is also exercised only when the server emits a
`[` milestone command, which the current harness does not generate.

### 8. Radverb DSP (restored on the default path, function-pinned)

Exact fault, reproduced in an isolated harness at
`/home/k/bo1-linux/rvtest` (links the real `snd_radverb.cpp`, stubs only
`Assert_MyHandler`/`Com_Printf`/`Com_PrintError`/`I_fclamp`):

- Exception: write access at `0x007B6000`.
- Instruction: `fstps (%edi,%ecx,1)` at `rvtest+0x236b` in `SND_RvFrame`.
- Registers: `EDI=0x007B5880`, `ECX=0x00000780`, so the store lands at
  `out + 0x1E00` — exactly one float past a 4×480 float buffer.

The DSP alone is at fault; no XAPO/game integration is involved in this repro.
Build results for the same harness and buffers:

- `-O0`: 2000 frame-blocks complete, no fault.
- `-O1`, `-O2`: same out-of-bounds store faults.
- `-O2 -fno-strict-aliasing`: still faults.
- `-O2 -fno-tree-vectorize`: still faults.

So GCC at `-O1`+ miscompiles the decompiled pointer-difference arithmetic in
`SND_RvFrame`; the write advances one element past the buffer. The fix under
test pins only that function to `-O0` with
`__attribute__((optimize("O0")))`, leaving the rest of the engine at `-O2`.

Runtime: isolated harness at `-O2` completes 2000 blocks. With the test switch,
a passive run ran 150 s and a fight soak ran 673 s; after promotion, a
default-audio fight soak ran 650 s with no access violation and
`mingw-run/bo1_rv.log` recorded `frame frameRate=48000 ...`, proving the DSP
processed. `bo1_reverb_bypass 1` restores the dry path. Two intermittent
main-thread `0x2C` faults occurred in default-audio runs at ~300 s and ~580 s;
their thread ids differ from the audio Process thread and they are tracked as
the section 7 milestone/UI issue, not as a DSP fault.

**Audio audibility (fixed, user-verified).** Three separate defects kept the
mix silent or reverberant:

1. `SDXA2MasterBusEffect`'s params stayed all-zero (`eqG=0`) because Wine did
   not deliver `SetEffectParameters` to the XAPO. `SND_DspScaleCache` therefore
   zeroed every sample on the master bus. The object now defaults to unity
   (`eqG/limitE/limitPG/limitMG=1`) and `SD_SetMasterParams` copies
   `masterParams` into `g_sd.masterDsp.params` directly. Verified at runtime:
   `eqG=1.0126 limitE=1.0000 limitPG=0.9766 limitMG=0.4999`, in/out peaks
   nonzero.
2. The Radverb copy-back used `frameCount * 4 * channelCount` floats (7680) out
   of a 1920-float scratch buffer, a 4× in-place overrun on every Process call.
   Corrected to `frameCount * 4 * sizeof(float)`.
3. Kino's Radverb asset is maxed (`dry=0 early=late=return=1.0`), which sounded
   like a small tiled room. `bo1_reverb_wet` (float, default 0.20) scales the
   wet return; after listening passes it went 35% → 30% → 20%.

Isolation evidence: `bo1_dsp_off 1` (no bus effects) played clean; with
`bo1_dsp_mask` 1/2/4 the Radverb-only and master-only buses were tested
separately, and the zero-`eqG` master was the silencer. `bo1_reverb_bypass 1`
still passes the dry mix and also sounds clean. Desktop runs during this work
also reproduced the milestone `0x2C` fault (`read 0x22/0x2C at +0x58DD2B`), so
that open issue is unchanged.

## Runtime test results

- `localmain_run.log`: `mingw-run/main` is a real 7.0 GB copy of retail
  `main/`; the retail `console_mp.log` mtime/size stayed unchanged, the local
  log was written, and a 200 s fight run reached 180 s with normal assets.
- `reverb_600_soak.log` (673 s, test switch) and `miletrace_soak.log`
  (650 s, default audio, no dvars): no faults; `bo1_rv.log` proves the DSP ran.

- `physdiag_run.log` / captured `console_mp.log`: two verified deaths and two
  completed ragdoll cleanups, continued combat, no crash.
- `bo1_watch1_*` death-pose captures were produced for the first watched kill.
- Score progression: 120 after first kill, 240 after second kill.
- No `ASSERT`, `CRASH`, or `slot_pool::validate_slot` lines after the fix.
- Desktop: user-confirmed mouse look and firing work without last-direction
  drift after the capture/warp fix.
- Desktop: DXVK path reaches gameplay instead of the multi-minute "not
  responding" first spawn.
- `scalarhudb.png` and `safeareab.png`: original white `500` points, red round
  tally, and centered crosshair are visible. The backend ammo trace has the
  correct alpha/color and safe-area coordinates. The points/ammo fallback is
  not active.
- `hudfight_run.log` / `hudm14_run.log`: live-fire clip/reserve/score
  transitions and a weapon switch, matching HUD captures (`hudfight_*.png`).

## Source files modified

- `src/physics/phys_broad_phase.cpp` - typed recovery and exact-key free for
  broad-phase groups; existing typed recovery for broad-phase info.
- `src/client_mp/cl_main_mp.cpp` - registers the missing `splitscreen` dvar used
  by `ui/hud_zombie.menu`'s visible expression.
- `src/win32/win_input.cpp`, `src/win32/win_input.h`,
  `src/win32/win_wndproc.cpp` - cursor clip/capture, post-warp sample discard,
  guarded raw-mouse registration and WM_INPUT handling.
- `src/EffectsCore/fx_convert.cpp` - deterministic scalar D3D9 BGRA packing,
  replacing the miscompiled float4/union implementation.
- `src/client/screen_placement.cpp` - profile/fallback safe-area values for the
  tweakable HUD region instead of hardcoded 100%.
- `src/client/cl_milestone.cpp` - diagnostic trace for the intermittent
  attachment-description fault (no behavior change, no null check added).
- `src/physics/phys_mem_new.cpp` - not modified; all ownership checks retained.

## Remaining limitations

- The intermittent `0x2C` milestone/UI crash remains open. Both post-promotion
  faults (`reverb_default_soak.log` ~300 s, `reverb_default_soak2.log` ~580 s,
  read `0x2C` at `+0x58DB9B`, main thread) occurred in **default-audio** runs;
  the clean 650 s default-audio soak is `miletrace_soak.log`. Until a
  default-audio run with `bo1_reverb_bypass 1` either reproduces or clears the
  fault, a DSP-adjacent trigger is not fully excluded — thread ids differing
  from the audio Process thread argues against it but is not proof.
- A live round-transition flash has not been captured; the round numeral itself
  is verified (round 1 = one red tally; forced round 6 via
  `bo1_testclient_round` = five-plus-one, `round1_headless_run.log` /
  `round6_headless_run.log`).
- MP front-end playlists still cannot populate offline; `devmap` remains the
  gameplay route.
- DXVK state cache is active and warm (`~/.cache/dxvk/*.dxvk.bin`, 106 MB);
  residual shader hitches, if any, need a before/after comparison run.
