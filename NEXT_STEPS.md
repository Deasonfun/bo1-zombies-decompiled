# BO1 Zombies Linux Port — Next Steps (write-up for the agent)

Date: 2026-11-25. Upstream: https://github.com/MisaDev4/bo1-zombies-decompiled
Local working tree: `/home/k/bo1-linux/misadev-bo1`, branch `linux-mingw`
(ahead of `main`; commit with `-c user.name="Hermes Agent" -c
user.email="hermes@local"`).

## 0. Ground rules (read first)

- The deliverable is a **Windows PE built with mingw-w64 i686 on Linux**, run
  under Wine + DXVK. Not a native port.
- A milestone counts only after it has been **exercised in the Wine runtime**,
  not merely compiled. Update `misadev-bo1/LINUX_PORT_STATUS.md` with evidence
  (log names, timestamps, screenshots) after each verified step.
- Do not weaken diagnostics: keep assertions, no speculative null checks, no
  exception suppression, no removing the crash filter. Test/diagnostic dvars
  (`bo1_testclient*`, `bo1_milestone_probe`, `bo1_reverb_bypass`) are probes, not
  fixes — don't leave behavior gated behind them permanently.
- Game data comes only from the user's own Steam install
  (`~/.steam/debian-installation/steamapps/common/Call of Duty Black Ops/`),
  already symlinked into `mingw-run/`.

## 1. Environment recap

- Build: `export BO1_HEADER_SHIMS=/home/k/bo1-linux/mingw-compat/include`,
  then `cd /home/k/bo1-linux/build-mingw && ninja` (clean = 1,253/1,253
  objects; the `corrupt .drectve` link warning is normal). Deploy:
  `cp -f BO1Zombies.exe /home/k/bo1-linux/mingw-run/`.
  `build-mingw/BO1Zombies.exe` and `mingw-run/BO1Zombies.exe` currently match
  (md5 `8e75dcef…`), HEAD = `be53d33` (Radverb default + milestone file traces).
- Run headless (Xvfb `:99` is already used for tests):

  ```sh
  cd /home/k/bo1-linux/mingw-run && DISPLAY=:99 \
  WINEPREFIX=/home/k/bo1-linux/wineprefix WINEDEBUG=-all \
  WINEDLLOVERRIDES="d3d9=n;dxgi=n" timeout 400 wine BO1Zombies.exe \
    +set bo1_zombies 1 +set logfile 2 +set net_ip 127.0.0.1 \
    +set r_fullscreen 0 +set r_borderless 1 +set vid_xpos 0 +set vid_ypos 0 \
    +set bo1_testclient_realwindow 1 +set bo1_testclient 1 \
    +set bo1_testclient_fight 1 +set bo1_testclient_god 1 \
    +set bo1_testclient_goto -99.3,-1256,83.8 \
    +set bo1_testclient_look -99.3,-1256,0 +devmap zombie_theater
  ```

  `+set bo1_zombies 1` is required (not `zombiemode`). Screenshots:
  `xwd -root -silent` + `ffmpeg -y -i`. Never pop a window on the user's
  desktop (`DISPLAY=:0`) without being asked.
- Crash diagnostics: the headless crash filter logs exception/module
  offset/registers. Symbolize RVAs with
  `i686-w64-mingw32-addr2line -e build-mingw/BO1Zombies.exe -f -C 0x<rva>`.
  RVAs are valid only for the exact binary that crashed — **copy the exe aside
  before rebuilding** or re-symbolize against a saved build.

## 2. Current verified state (do not regress)

- Boots, main/options menus, Zombies (`devmap zombie_theater`), full fight
  loop: walking, firing, kills, score, respawns, ragdoll cleanup across
  repeated deaths.
- HUD: points, clip/reserve/reload, score, crosshair, weapon switch, Quick
  Revive perk icon (script-created, renders through the normal pipeline).
- DXVK (Proton 10 i386 `d3d9`/`dxgi` in the prefix's syswow64, originals in
  `wineprefix/dxvk-backup/`); mouse capture/warp fix in place.
- Radverb DSP fault root-caused (GCC -O1+ miscompile of `SND_RvFrame` pointer
  arithmetic → OOB store) and fixed by `__attribute__((optimize("O0")))` on
  that one function. `bo1_reverb_test 1` passed 150 s passive + 410 s fight
  (runs `reverb_pinned_run.log`, `reverb_fight_soak.log` — clean).
- Latest soaks on the current binary (`sortpass_run.log` 13:12,
  `reverb_pinned_run.log` 13:18, `reverb_fight_soak.log` 13:21, all Nov 25)
  show **no page faults**. Older faults in `longcap_soak.log` (12:46,
  read `0x2C`) and `reverb_nohud_run.log` (12:56) predate the current
  binary — see step B for the caveat.

## 3. Next steps, in priority order

### A. Promote the reverb fix to default audio — DONE

The real DSP is now the default path in `SDXA2RadverbEffect::Process`;
`bo1_reverb_bypass 1` restores the dry path. `SND_RvFrame` keeps the
`optimize("O0")` pin and a comment pointing at the isolated repro
(`/home/k/bo1-linux/rvtest`; `-O0` passes, `-O1/-O2` fault at
`fstps (%edi,%ecx,1)` one float past a 4×480 buffer).

Verification: 673 s fight soak with `bo1_reverb_test 1` (pre-promotion binary),
then 650 s default-audio fight soak with no dvars and no fault;
`mingw-run/bo1_rv.log` recorded `frame frameRate=48000 ...`, proving the DSP
processed. Two other default-audio runs hit the intermittent main-thread `0x2C`
fault (section 7 / step B), not the audio thread. Committed in
`linux-mingw: make the Radverb DSP the default audio path`.

**Audio is now audible and user-verified (2026-11-25, commits `7fc46a5`,
`cc7df89`, `1092df3`).** Three stacked defects were keeping the mix silent or
over-reverbed:

1. Master bus params never reached the XAPO (`eqG` stayed 0, so
   `SND_DspScaleCache` zeroed every sample). Defaults are unity now and
   `SD_SetMasterParams` copies into `g_sd.masterDsp.params` directly
   (runtime: `eqG=1.0126`, nonzero in/out peaks).
2. Radverb copy-back overran 4×: `frameCount * 4 * channelCount` copied 7680
   floats from a 1920-float scratch buffer per block; now
   `frameCount * 4 * sizeof(float)`.
3. Kino's reverb asset is maxed (dry=0, early/late/return 1.0); new
   `bo1_reverb_wet` scales the wet return, tuned 0.35 → 0.30 → 0.20 by
   listening (user-approved balance).

Isolation switches: `bo1_dsp_off`, `bo1_dsp_mask` (1=radverb, 2=world,
4=master), `bo1_reverb_wet`, `bo1_reverb_bypass`.

**A/B control — DONE, DSP exonerated empirically.** See step B for the full
dry-path record (`3a4c497`).

### B. `0x2C` crash — FIXED (broad-phase tail-padding bug)

**Result: fixed and verified.** `broad_phase_group::m_list_bpi_head` sits at
`0x4C` (MSVC reuses the base tail padding) while `sizeof(broad_phase_base)` is
`0x50`. The decompiled `v19[1].m_trace_aabb_min_whace.x` indexed a
`broad_phase_base*`, read `+0x50` = `m_bpi_count`, and used the count (12) as
the child pointer — hence `fsub [esi+0x20]`, `esi=0x0C`, on grenade explosions.
Both group walks now use `((broad_phase_group *)v)->m_list_bpi_head`, with
static_asserts pinning the real offsets. Two 420 s grenade soaks
(`bo1_testclient_fightweapons frag_grenade_zm`) are clean; a third is running.
The milestone file traces were correct to stay empty — milestone code was not
involved.

**2026-11-25 correction — the fault is physics, not milestones.** The crash
filter prints the offset from the PE base (`BO1Zombies.exe+0x58E0FA`), but the
PE image base is `0x400000`, so `addr2line` must be given the full VA
(`0x98E0FA`), not the offset. Every earlier symbolization used the offset and
therefore pointed at `cl_milestone.cpp`; that attribution was wrong.

Reproduced deterministically with the existing grenade harness:

```sh
bo1_testclient_fightweapons frag_grenade_zm   # throws a frag every 4 s
```

Fault: exception `0xC0000005`, read at `0x2C`, thread 36 (main), registers
`esi=0x0000000C edx=0x0000000C ebx=0x10760FE0 ecx=0x10774810`.
`BO1_HEADLESS CODE` = `D8 66 20` → **`fsub dword ptr [esi+0x20]`**. Symbolized
against the exact exe: `Z28axis_aligned_sweep_and_prune24process_active_pair_listEv`
at `src/physics/phys_broad_phase.cpp:3697`:

```cpp
for (i = (broad_phase_info *)LODWORD(v19[1].m_trace_aabb_min_whace.x); i;
     i = (broad_phase_info *)i->m_list_bpb_next)
    v32.x = v17->m_trace_translation.x - i->m_trace_translation.x;
```

`i` is the child list head of the second broad-phase group (`v19`), and it is
`0x0C` — a stale/freed small value, so the group's `m_list_bpi_head` is bad or
`v19` itself is a reused allocation. This fires when a grenade explodes: many
bodies/ragdolls are destroyed while the SAP pair list still references their
group. The milestone file traces never fired because the milestone code was
never involved.

Next: determine whether the destruction races a physics job (test in progress
with `sys_smp_allowed 0`), or whether group/bpi teardown leaves the SAP pair
list or `m_list_bpi_head` dangling. Do not add a null check on `i`; fix the
lifetime/unlink. Keep `bo1_testclient_fightweapons frag_grenade_zm` as the
deterministic repro.

<details><summary>Earlier milestone notes (symbolization now known wrong)</summary>

Status: the type 2/3 unwritten out-parameter and the type 1/7 sort-bound clamp
are fixed, but the current binary still faulted twice in default-audio soaks:
`+0x58DB9B` in `CL_GetInGameMilestoneLocalizedDesc`, `eax=0x10794740`,
`esi=0x0000000C`, `bad=0x2C`, main thread id 2780 (audio Process thread was
2940). File traces at `CL_GetMilestoneData`,
`CL_GetInGameMilestoneLocalizedDesc` and `CG_DisplayMilestoneComplete`
(`bo1_mile_trace.log`) stayed empty, so the in-game entry point was not reached
and the EIP is still unreliable. The fault is not the Radverb thread.

Next: the A/B control is complete (dry-path record below) — the fault is
audio-path-independent and purely the milestone/UI issue. On the next crash,
capture the `BO1_HEADLESS CODE`/`RAWSTACK` pair and symbolize the instruction
boundary **against the exact exe that crashed** (the EIP keeps moving across
rebuilds: `+0x58D8CB` → `+0x58DB9B` → `+0x58DD2B`). Treat the `0x2C`/`0x22`
values as `challenge`/object + offset until an instruction boundary is
confirmed. If CODE/RAWSTACK still under-determines the site, add a vectored
handler that dumps the full stack and module map for the main thread. Do NOT
add defensive null checks.

Dry-path A/B result: `dry_bypass_soak.log` (650 s) and `dry_bypass_soak2.log`
(650 s) were clean, but `dry_bypass_soak3.log` faulted at ~5 min with the same
`bad=0x2C`, `esi=0x0000000C`, `edi=0x10756B08` and main thread. The fault is
therefore **not** dependent on the Radverb DSP; the DSP is exonerated
empirically, not just by thread id. The default-audio record is 1 clean /
2 faults, the dry record 2 clean / 1 fault — same underlying bug.

The new EIP `+0x58DD2B` resolves near the WEAPON case of
`CL_GetInGameMilestoneLocalizedDesc`, but the file traces at
`CL_GetMilestoneData`/`CL_GetInGameMilestoneLocalizedDesc`/`CG_DisplayMilestoneComplete`
never fired, so the EIP is still not a reliable instruction boundary. The crash
filter now also logs 16 instruction bytes at EIP and 24 raw stack words
(`BO1_HEADLESS CODE` / `BO1_HEADLESS RAWSTACK`) to settle this on the next
fault.

A 900 s soak on the next binary instead hit a **different** long-run failure:
an assert breakpoint (`0x80000003`) with the assert
`xanim.cpp:1984`: `info->animParent.flags & XANIM_LOOP_SYNC_TIME ?
(currentAnimTime < 1.f) : (currentAnimTime <= 1.f)`. The raw stack held that
assert string. `bo1_xanim.log` now records `oldTime`, `dtime`, computed time,
cycle and flags at that assert; a following 900 s soak was clean, so it is
intermittent too. This is separate from the `0x2C` AV and must not be
suppressed.

<details><summary>Original B notes</summary>

1. `md5sum` the exe referenced by each faulting log's build log
   (`layout_build.log`, `nullbuf_build.log` timelines) or simply re-run the
   same long-capture soak configuration on the current binary for ≥ 600 s.
2. If it faults again on the current binary, symbolize the new EIP against
   the saved crashing exe; the faulting instruction has historically been
   `mov 0x20(%eax),%eax` after `cmp $0xfff,%eax` in
   `CL_GetFrontEndMilestoneLocalizedDesc`. Keep the existing
   `bo1_milestone_badstat`/provenance traces; add file-based logging
   (`fopen`/`fprintf`) if console lines are lost at crash time.
3. If clean across ≥ 2 long soaks, mark the crash **mechanism-fixed,
   original trigger unreachable** (the MP Combat Record menu that drives it
   doesn't exist in the SP executable — `MULTIPLAYER` opens `main_main_sp`)
   and stop carrying it as a blocker. Do NOT add defensive null checks to
   "make it go away".

</details>

</details>

### C. Round-number visual verification — DONE (numeral; transition flash still optional)

Headless-client back-buffer captures (`bo1_headless 1`, `bo1_headless_client 1`,
`bo1_shots "90000"`) show the round tally through the normal HUD pipeline:

- Round 1: one red tally (`round1_headless.jpg`).
- Forced round 6: `bo1_testclient_round 6` logged
  `level.round_number 5 -> 6`; the tally shows five marks plus one
  (`round6_headless.jpg`).

A live round-over/round-start flash capture is still not attached, but the
numeral itself updates correctly. Original notes below.

<details><summary>Original C notes</summary>

1. Use `bo1_testclient_round` (registered in
   `src/game_sp/g_sp_headless_labs.cpp`) to force/advance the round
   deterministically during a fight run.
2. Script timed captures around the transition: `xwd -root -silent | ffmpeg`
   every ~10 s across the round boundary (the earlier `roundcap_*` attempt
   produced identical frames — check the capture actually hits the transition
   window; the round-start flash is brief, so 2–5 s spacing is better).
3. Crop/zoom the round-tally region and confirm the numeral changes (e.g. 1 →
   2). Attach both frames to the status doc.

</details>

### D. Stop writing into the retail install — DONE

`mingw-run/main` is now a real 7.0 GB copy of the retail `main/` directory, not
a symlink. Verified with a 200 s fight run: the retail
`main/console_mp.log` mtime/size stayed unchanged, `mingw-run/main/console_mp.log`
was written locally, and gameplay reached 180 s with assets loading normally
(`localmain_run.log`).

### E. DXVK hitching (quality of life) — no action needed

DXVK state cache is active: `/home/k/.cache/dxvk/546449e0…dxvk.bin` is 106 MB
and its mtime (Nov 23) predates the recent soaks, i.e. the pipeline cache is
already warm and no new shaders were added. No `dxvk.conf` in the prefix and no
per-exe cache file; defaults are in effect. Remaining occasional hitches are
first-encounter loads, not a cache failure.

### F. Smaller open items

- **GSC `poweron` mod**: not a decomp-engine mod. The only copy is
  `/home/k/bo1-linux/t5jool/parked-mods/poweron` (retail T5Jool GSC). It is not
  in `misadev-bo1/mods/` and the decomp build has no matching script hooks, so
  there is nothing to verify in this port; it stays owned by the T5Jool path.
- **Console text injection** (`xdotool type` via DirectInput) is unreliable;
  low priority. Alternative: drive the console through the existing test
  switches or add a small named-pipe/file command hook if a genuinely
  interactive console is ever needed.
- **MP front-end playlists** don't populate offline; `devmap` remains the
  gameplay route. Only chase this if front-end navigation itself becomes a
  goal (see recent `menu*.png`/`mp*.png` capture work).

### G. Housekeeping (giant logs removed; artifact grouping pending)

Deleted the 6 GB of strays: `wine_run6.log`, `wine_seh.log` (3.0 GB each) and
the 170/162 MB `milestone_fight.log`/`milestone_repro.log`. The remaining
one-off logs/captures are still in `/home/k/bo1-linux`; moving them into
`experiments/<date>-<name>/` is still a nice-to-have, not required for
correctness.
- Keep `LINUX-PORT.md` (build-side notes) and `LINUX_PORT_STATUS.md`
  (runtime evidence) as the two canonical docs; this file
  (`NEXT_STEPS.md`) is the task queue — update it as items close.

## 4. Suggested order of work (current)

Queue status: A, C, D, F, G closed; E no-action (cache warm); **B is the only
open blocker** and gates everything below, because a crash that fires 300–580 s
into a soak will also fire in a real play session.

1. B — milestone `0x2C`: A/B done (DSP exonerated); next crash needs the
   CODE/RAWSTACK pair symbolized against the exact crashing exe. Also track
   the intermittent XAnim `LOOP_SYNC` assert (`bo1_xanim.log`); do not
   suppress it. No null checks.
2. Phase 2 item 1 (human playability) — audio is audible and user-verified,
   so a real play session is now meaningful; can start in parallel with B
   since it is mostly scripting and manual observation (and a 30+ min human
   session is itself the best B repro attempt).
3. Phase 2 items 2–3 (bootstrap, regression soak).
4. Phase 2 item 4 (upstreaming) and 5 (mods), then stretch goals.

Each step ends with: build clean, deploy exe, headless runtime evidence
captured, `LINUX_PORT_STATUS.md` updated, commit on `linux-mingw`.

## 5. Phase 2 — strategic direction (proposed, not yet scheduled)

The harness-verification era is over: the engine boots, plays Zombies, has
working HUD/physics/input/audio, and no longer touches the retail install. The
project's center of gravity should shift from "prove subsystems work" to
"make it a usable, shareable, self-protecting port". Ranked by value:

### 1. Human playability milestone

Everything so far was proven by test clients, not a player. Deliverable: a
person sits down and plays Kino der Toten on the desktop.

- `play.sh`: DONE (`905c08a`). Desktop launch with correct
  `DISPLAY`/`XAUTHORITY`, DXVK overrides, no test dvars, `BO1_RES`/`BO1_POS`
  overrides, refuses to start a second instance. Syntax-checked and its
  already-running guard was exercised; a real desktop session is still the
  acceptance test.
- Settings persistence: `mingw-run/players` is now a real local copy (the
  symlink into the retail install was removed; `config.cfg` was being written
  there). Verify writes land locally and the retail mtime stays unchanged.
- Desktop behaviors the harness never exercised: alt-tab, window move/resize,
  resolution change, ESC menu → resume → quit-to-menu → relaunch into a map.
- One long human-style session (30+ min, real inputs) as the acceptance test;
  any `0x2C` fault during it re-opens B with a genuine repro path.

### 2. Reproducible bootstrap

All build knowledge currently lives in this tree and in agent notes. Rewrite
`prepare-bo1.sh` into a one-command bootstrap on clean Ubuntu: deps
(mingw-w64 i686, cmake, ninja, wine, Proton DXVK DLLs), header shims,
configure, build, `mingw-run/` layout (real `main/` copy, symlinks for the
rest), wineprefix setup with DXVK. Document in `LINUX-PORT.md`. This is the
difference between "my machine runs it" and "anyone can build it".

### 3. Automated regression soak

Multiple interacting subsystems (physics, HUD, audio, milestones) are now
live; a regression in one can masquerade as a bug in another. Nightly (or
pre-commit) script: build → deploy → 600 s headless fight soak → grep for
page faults/asserts → append one line to a results log. Cheap insurance;
would have caught the reverb-promotion faults immediately instead of
mid-investigation.

### 4. Upstream the universal fixes

Several fixes on `linux-mingw` are not Linux-specific — they are real engine
bugs that MSVC happened to hide or that break any GCC/Clang build:
`phys_broad_phase` allocation-base recovery, `fx_convert` BGRA packing,
`live_stats` type 2/3 routing + sort-bound clamp, `screen_placement` safe
area, and the `SND_RvFrame` miscompile (at minimum as a documented GCC
workaround). Split the branch into "portability shims" (compat headers, CMake
GCC branch, header case aliases — keep local) vs "engine fixes" (offer to
MisaDev4 as PRs/issues). This also cross-validates the fixes against the
original MSVC target and gives the project community visibility.

### 5. Modding pipeline on Linux

The repo's stated purpose is engine-level mods. Verify what a modder can
actually do here: load a GSC mod from `mods/`, and check whether the in-repo
`tools/` (map kit, launcher) build under the same mingw path or need Wine.
Document the working mod workflow; engine-mod support is what makes this port
more than a curiosity.

### 6. Stretch: local co-op / listen server

`net_ip` and the MP code paths exist. Two Wine instances, one hosting a listen
server on localhost — if Zombies co-op works locally, it's the headline
feature of the whole port. High risk (networking under Wine, split-client
timing), so only after 1–3 are solid.

### 7. Long shot: native Linux target

The Wine+DXVK path works; a native SDL2/Vulkan platform layer (T5Jool-style)
is a different project. Park unless the user explicitly wants native.
