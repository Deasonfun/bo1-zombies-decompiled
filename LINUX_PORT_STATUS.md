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

1. **HUD counter menu text does not rasterize.** Ammo/points menu items execute
   and queue draw commands, but `weaponinfo_zombie`'s text art does not reach
   the screen. A verified effects-path fallback now draws points (bottom-left)
   and clip ammo (bottom-right) from live player state. Round-text hudelems still
   work; health/round-number/perk icons remain outstanding.
2. Radverb/XAudio2 reverb processing remains bypassed (`SDXA2RadverbEffect::
   Process` early-return). Dry audio is unaffected.
3. The GSC `poweron` mod is still unverified in-game.
4. DirectInput console text injection via `xdotool type` remains unreliable.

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

### 5. HUD counter text (fallback)

`weaponinfo_zombie` loads, its menu visible expression is true (after
registering `splitscreen`), and `CG_OwnerDraw`/`CG_DrawPlayerWeaponAmmoClip` run
with valid weapon, font, color and screen coordinates. `UI_DrawWrappedText` and
the menu text commands are queued with direct-screen tags, but the glyphs do not
reach the back buffer, while hudelem text drawn immediately afterward does.

A direct comparison at the same coordinates showed the effects text path
(`CL_DrawTextPhysicalWithEffects`) renders reliably. `CG_Draw2DInternal` now
draws points and current clip ammo through that path after the foreground HUD
elements, reading `cgameGlob->bgs.clientinfo[local].score.score` and
`BG_GetAmmoInClip`. This is a verified compatibility fallback, not a replacement
of the menu system; the original menu text path remains the open bug.

## Runtime test results

- `physdiag_run.log` / captured `console_mp.log`: two verified deaths and two
  completed ragdoll cleanups, continued combat, no crash.
- `bo1_watch1_*` death-pose captures were produced for the first watched kill.
- Score progression: 120 after first kill, 240 after second kill.
- No `ASSERT`, `CRASH`, or `slot_pool::validate_slot` lines after the fix.
- Desktop: user-confirmed mouse look and firing work without last-direction
  drift after the capture/warp fix.
- Desktop: DXVK path reaches gameplay instead of the multi-minute "not
  responding" first spawn.
- `hudcleanb.png` / `hudclean_run.log`: 1280x720 headless gameplay shows points
  `500` bottom-left, clip ammo `8` bottom-right, and the scripted `Round` text.
  The HUD menu's own text remains absent, confirming the fallback is the active
  path.

## Source files modified

- `src/physics/phys_broad_phase.cpp` - typed recovery and exact-key free for
  broad-phase groups; existing typed recovery for broad-phase info.
- `src/client_mp/cl_main_mp.cpp` - registers the missing `splitscreen` dvar used
  by `ui/hud_zombie.menu`'s visible expression.
- `src/win32/win_input.cpp`, `src/win32/win_input.h`,
  `src/win32/win_wndproc.cpp` - cursor clip/capture, post-warp sample discard,
  guarded raw-mouse registration and WM_INPUT handling.
- `src/cgame_mp/cg_draw_mp.cpp` - effects-path HUD fallback for live points and
  clip ammo, drawn after foreground hudelems.
- `src/physics/phys_mem_new.cpp` - not modified; all ownership checks retained.

## Remaining limitations

- The original HUD menu text (`weaponinfo_zombie`) still does not rasterize;
  points and clip ammo are supplied by the effects-path fallback. Reserve ammo,
  health, round number, and perk icons are not yet drawn by the fallback.
- Reverb is bypassed, not restored.
- MP front-end playlists still cannot populate offline; `devmap` remains the
  gameplay route.
- The run directory still symlinks the retail `main/` folder, so the engine
  writes `console_mp.log` into the installed game directory.
- DXVK shader compilation causes small hitches as new effects are encountered;
  gameplay is responsive but not yet fully smooth.
