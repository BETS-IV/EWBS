# EWBS 0.5.3 — regional collision and repeatable tests

Author: Caught_You_Lackin/BET

Four clips, pose-weighted additive playback and static contact-plane clearance. Replay v4 with legacy v1/v2/v3 decode. Existing 0.5.1 companion remains compatible; use Update-EWBS.ps1.

See ../START-HERE.txt for the new two-DLL installation, F8 test and limitations. All the existing blood settings below remain applicable.

# EWBS 0.4.4 — expanded blood art and injury mobility

Native C++17 plugin for Door Kickers 2 v1.16 (internal version 116), DK2 Modloader API 3.
**Source and bundled art; Windows DLL must be built on the user's PC.**
0.2.2's native spawn, Init, scale changes and timed deletion were verified in two live probes. 0.3.0 introduced automatic effects; 0.4.0 extends that backend. No new body-attached decals, forced limp animation, gibbing, dismemberment, damage amount changes, Euphoria modifications or stock game file replacements.

## What's new in 0.4.4 — replay blood

- Register the DK2 Modloader API 3 replay section `ewbs.groundmarks`. Successful automatic pool, splatter, directional smear and bloody footprint placements are recorded with game time, actual world position, selected art ID, rotation, scale and pool expansion duration/target; interrupted pool growth is frozen at the recorded game time.
- The Modloader writes this small versioned section directly into the native replay file. Playback restores the recorded ground marks, independently of the currently selected pool chance, bleeding time, trail/footprint toggles or RNG. Live simulation and gameplay modifications remain off in playback. Native impact effects are left to the game.
- Replay time drives growth; rewind removes future marks and shrinks existing pools; seeking forward restores prior marks in batches of up to eight native creation attempts per frame. Replays with no EWBS section (including ones recorded before 0.4.4) do not invent new marks. F6 diagnostic test marks are not recorded.
- The supplied API 3 documentation specifically allows replay load and MAP_LOADED in either order. Loaded data is kept separate from the completed mission recording and validated before any native spawns (bounded count, allowlisted resource IDs, finite coordinates/scale/time, unique event IDs).
- Test on a **new mission** with EWBS enabled in Automatic mode. Finish the mission and select the in-game replay. Watch a downed body's pool grow, then seek forwards/backwards, restart, and try a saved replay after reopening the game. Expect `EWBS replay recording: registered`, `EWBS replay saved`, `EWBS replay loaded` and `EWBS replay placed` in dk2ml.log. Replays created before this update cannot recover original cosmetic data. Keep EWBS and its art assets installed when watching.
- Replay output is a record of original world positions, not a new calculation from potentially different replay ragdoll physics. Native playback placement, seek cleanup and file persistence need in-game validation.
- Offline fake-runtime playback and serialization tests: PASS (load/map order, immediate-watch save, exact art and frozen growth, rewind, forward seek, old replays, malformed data). Existing tests and C++ syntax check also pass.

## What's new in 0.4.3 — concealed injury tracking

- The 0.4.2 live log established that the renderer did create nine trails, including a footprint for enemy 28 when visible. Earlier through-wall hits for that same enemy reported client HP 100/100 and were excluded by fog-of-war filtering; subsequent summaries reported zero visible injured humans. Upon later direct encounter, its client HP was 29, then it died 138 ms after the heavy-injury hit. Ground rejection and spawn rejection were both zero.
- On v1.16, optionally hook the verified `GameServer::Update` and copy authoritative human IDs, HP and roots on the update thread, before passing only POD snapshots to the client main thread. Match by existing client ID and max HP. The client still owns all cosmetic placement; no server memory is modified and no server pointers cross threads. Fresh snapshots must be available; otherwise fall back to original visible client tracking. This path is local single-player only, disabled in replays/co-op/diagnostic/probe modes.
- **Trails from hidden enemies** toggle defaults ON to support the user's through-wall test, and may reveal previously concealed movement through fog depending on engine material behavior. Turn OFF to retain visible-only trails. Hidden walking paths use the authoritative server root only when a matching client human exists; hidden pools are not enabled. The native fog system may still hide the actual marks until the location is revealed. User-saved settings remain.
- Confirmed server HP loss also refreshes bleeding on later hits even if the injury class is unchanged. No speculative bleeding from armor damage amounts alone.
- New diagnostics: `EWBS authoritative server snapshots` at startup and `server`, `matched`, `hiddenInjured`, `serverInjured`, `unmatchedInjured` counts in trail summary; first twenty successful trail placements include human ID, walking flag and footprint variant. Per-human summaries include hidden flag and authoritative HP. The regression model tests pass; native snapshot hook and actual fog/render behavior require game validation.

## What's new in 0.4.2 — walking trail fixes

- Confirmed light/heavy injury now establishes a minimum finite bleeding intensity, including tiny hits or injuries without a captured damage event. The configured bleeding time starts with observed injury and refreshes on a new hit or injury-state change. It still expires; healing stops emission. Both player and enemy use the same rules; 0.4.2 restricted trails to visible units.
- Living trails use the entity's world/feet position, independent of animation bone availability. The original bone path remains for ragdolls and is a fallback for a missing root. Walking ground rays originate near the feet, and reject floors too far vertically from the root. Pool placement and probability are unchanged.
- Normal projected splatters now use a larger base multiplier (0.42 instead of 0.13). The game's splatter template has size 0.5 m, making prior marks potentially only a few centimeters wide. Footprint scale is unchanged.
- A rejected floor ray or failed native spawn no longer consumes the trail mission budget. Existing per-frame/native caps remain.
- Every three seconds the log records visible injury count, valid roots, bleeding/movement, trail requests, confirmed native placements, floor/spawn/work rejections and used trail budget. First six native trail render states and first eight failed floor samples are also logged. Version 0.4.2 did not report hidden units; 0.4.3 adds details only when the new hidden-trails option is enabled.
- To test, use Automatic blood mode on a fresh mission; enable Trails, use 0% Footprint chance for a native-splatter-only test, wound a visible enemy without killing them, and observe several meters of movement within the configured bleeding time. Repeat with 100% Footprint chance. If no marks appear, send the complete log containing `EWBS trail summary`, `EWBS trail unit`, `EWBS spawn request` and any `EWBS trail floor rejected` or `automatic trail after Init` entries. Existing user-saved settings are retained.
- Offline regression tests pass, including a 1-HP injury without bones, stationary root with animated bones, no fog bridging, expiry/refresh and refund of failed trail reservations. Actual live-game validation remains necessary.

## What's new in 0.4.1

- **Blood pool spawn chance** integer slider (0–100%, default 100%) in Modloader. Existing settings files default to 100% until changed; the selection is saved to settings.ini.
- One probability roll per eligible, settled downed character (player or enemy), including incapacitations. A failed probability roll does not retry on later frames, movement, or fog changes. An approved roll preserves existing floor-ray retries and ragdoll relocation behavior. A revived human gets a new roll on the next downing. Mission restarts use a fresh seed.
- Changes apply to new rolls; 0% also blocks any further automatic pools from previously approved bodies. Existing pools, manual F6 probes and trail effects are unaffected. 100% retains the original eligibility, settling, floor and budget requirements.

## What's new in 0.4.0

- All ten supplied blood pool textures plus the three existing EWBS pools (13 total), selected by a mixed effect-ID hash. All 10 imported images preserve their shape, aspect and alpha, padded to square DDS BC3 with a full mip chain.
- Four individual shoe marks extracted from the supplied bloody footprint sheet. Living injured humans randomly get either a footprint or a standard native blood drop (40% chance by default). Consecutive marks of the same kind are possible. When a footprint is chosen, foot side alternates, with two optional artworks per side and heading derived from the traveled segment. Downed bodies only receive drops or directional smears. The footprints use the same BasicEntity renderer as pools, not replacements for the game's atlas.
- Wounded characters already injured when first encountered can now emit a finite trail, even without a new hit. No allegiance filter: visible player-controlled humans and visible enemies use the same rules. Hidden enemies did not emit additional marks until the optional 0.4.3 local-server path.
- Optional local single-player injury speed modifier for both sides: light 10%, heavy 25% reduction relative to native default movement speed. The matching v1.16 executable verifies Human_Server::GetDefaultMoveSpeed returns a float and is used by UpdateMovementSpeed. The safe post-hook leaves the engine's normal calculation intact, applies the configured factor once per call and leaves unhurt/downed units alone. Disabled in diagnostics, probe, replay, coop, or if network/speed symbols cannot resolve. No health or weapon damage is changed. Actual movement behavior must be tested in game.
- Vanilla already defines three light and three heavy body-damage textures in effects/human_damage_effects.xml; Brizfects replaces those same six files. EWBS leaves them intact. New body-attached ground decals are **not implemented**: no verified model-space projection or stable attachment pipeline. No dedicated limp animation was found in the provided animation sets, so no forced limp is implemented.
- POOL_ART_PREVIEW.png shows all 17 converted art variants. No game texture is overwritten.

## Existing behavior from 0.3.0

- Automatically starts a pool under a recently downed character after their visible ragdoll settles. Injury severity and pool size setting control the final radius.
- Radius is now a smooth finite-duration cubic curve (per game frame, not per 100-ms model update). Starts small, accelerates and then settles exactly at the target. Pauses with game time.
- A moving corpse leaves any old pool in place at its current size; if it settles again more than 0.65 m away, a new pool may start. Preplaced corpses do not generate effects.
- One trail emitter per human, irrespective of number of active wounds. Spaced by distance along the actual sampled segment, scaled by injury and remaining bleeding. Smaller organic projected drops for moving wounded people; occasional directional smears for moving downed bodies. Stops when stationary or bleed time expires.
- Three original transparent dark-red pool textures (retained alongside the 10 imports), using the known working native BasicEntity/puddle renderer. Unique filenames, DDS BC3 full mip chains, and three new unique XML templates. No game or Brizfects textures copied/replaced. Native splatter/streak atlas remains compatible with whichever mod supplies it.
- Optional Custom pool artwork toggle. If custom templates are unavailable, the mod falls back to the already-tested vanilla mark and logs a warning.
- Verification script fixed: single-candidate Init lookups compare the human-readable symbol names.

## Build and install on Windows

Prerequisites:
- DK2 Modloader (the supplied 2.0.3 API/template; the test log shows 2.0.2 with API 3).
- Visual Studio 2022 / Build Tools with Desktop development with C++, MSVC x64, CMake and Ninja.
- Current matching DoorKickers2.exe/PDB in the game directory.

1. Extract the whole ZIP. Close the game (including the sandbox executable).
2. Open PowerShell in the extracted `ewbs` directory.
3. Run:

   ```powershell
   .\tools\build-verify-install.ps1 -GameDir 'F:\Steam\steamapps\common\DoorKickers2'
   ```

   The script first checks candidate native names/layouts with symtest, then compiles Release x64, dry-runs the plugin, and installs it only if the dry run succeeds.
   Expect `plugin init returned 0` / exit 0. If any step fails, send the terminal output, not just a screenshot.
   If script execution is blocked, invoke from a clean PowerShell instance with `powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\build-verify-install.ps1 -GameDir 'F:\Steam\steamapps\common\DoorKickers2'`.
   This per-process setting does not change your system's execution policy.
4. This replaces the previous EWBS Debug folder of the same name in `%LOCALAPPDATA%\KillHouseGames\DoorKickers2\mods_upload\ewbs\`. Keep a backup of your old working DLL if desired. Do not load both versions.
5. Enable EWBS in Mods and restart the game. Start the sandbox executable via your normal Modloader-compatible launch process.

## Test sequence

Choose a disposable single-player mission. Keep Euphoria enabled. If Brizfects is installed, it may remain enabled, but if there are issues try again without it.

### A. Brief artwork probe (recommended)

Because custom pool templates are new, verify them before stress testing:
1. In Modloader > EWBS, set Mode to Native rendering probe; enable Custom pool artwork. Restart the mission.
2. Kill one enemy and let the ragdoll settle. F6 creates an oversized custom pool at scale 0.25, growing smoothly to 0.85 over six game seconds.
3. F6 again makes a large native directional decal and a footprint on opposite sides of the body. F6 once more schedules deletion of all three.
4. Expect `EWBS pool art: 13/13 custom templates resolved; footprints 4/4` and `EWBS probe cleanup confirmed` in the log. If fallback occurs, check whether mod/entities/ewbs_pools.xml and all 17 DDS files were installed. If the custom art renders incorrectly, disable Custom pool artwork and restart mission; send log/screenshot.

### B. Automatic blood

Select Automatic blood (experimental) and restart the mission. No hotkey needed.
- Kill one enemy on flat ground, wait 1–2 seconds for the body to settle, then watch for the pool to spread over seven game seconds. Vanilla impact splatters still happen.
- Shoot an enemy without killing them; observe whether they leave a mixed trail while moving. A stationary wounded enemy should not paint repeated trails. Repeat with a wounded player-controlled unit.
- Set Footprint chance to 1.00 for a short isolated test: only shoe marks should appear on living trails. Check heading, side placement and scale. Then set 0.00: only native blood drops. Return to 0.40 for random mix. Restart between comparisons.
- Time the same straight movement path with an uninjured, lightly injured, and heavily injured player unit; repeat for enemies where practical. Compare mobility toggle on/off with identical equipment, stance and movement command. Check the two mobility log messages; movement may already have native modifiers and a reduction is relative to the native result.
- Test more enemies, including moving/sliding ragdolls. Old pools should remain fixed.
- Pause/resume while a pool grows. Growth should pause and resume with game time.
- Restart and check no FX from prior mission remain.
- Try disabling Pools and Trails independently.

Do not test in multiplayer; live simulation is suppressed in replays and recorded visual effects are restored by 0.4.4. Native automatic behavior is not yet empirically verified. If a crash, return to Diagnostics only and send the crash log. Ground effects are visual; the optional speed hook is a gameplay change. No team filtering (both sides). Mobility is guarded against replay and coop; do not use this experimental build in multiplayer. Pool raycasts currently check flat floor center; artwork can overlap walls or nearby objects, especially with a large size setting.

## Settings and recommended starting values

- Mode: Automatic blood (experimental)
- Pools / Trails: on; Custom pool artwork: on
- Blood pool spawn chance: 100%; set 0% for trails without automatic pools, or an intermediate percentage for variation.
- Pool scale: 0.52 (render-template multiplier, not a measured radius)
- Pool growth duration: 7 s, actual time to target
- Trail spacing: 0.26 m base; light injuries have greater spacing
- Trail size multiplier: 1.0; increase if too small at usual zoom
- Bloody footprints: on; Footprint chance: 0.40; Footprint scale: 0.18 (separate from native trail size)
- Injury movement penalty: on; Light injury speed reduction: 0.10; Heavy injury speed reduction: 0.25. Set 0.00 or disable the toggle to keep native speed.
- Bleeding time: 32 s (scaled by wound severity)
- Mission budgets: 32 pools and 120 drops, hard cap 200 native handles
- Arm threshold: 0.15 m, only affects trail anchor and original optional diagnostic overlay (not skin rendering)
- F7 toggles diagnostic overlay, F6 runs probe in probe mode only

Previously saved settings remain active; manually change old values if desired. Mode changes require mission restart. Asset toggles govern future spawns; restart for a clean comparison. Drops/pools remain for the mission. Caps are total attempts, not an eviction ring. New package uses unique assets installed by the existing install script; it does not modify original game files.

## What to send back

Complete dk2ml.log from launch and automatic gameplay through at least one kill, injury/movement test, and ideally one pause/resume. Important log strings: `EWBS pool art`, `EWBS automatic pool`, `EWBS spawn request`, `EWBS pool growth complete`. Also look for `EWBS mobility hook`, `EWBS mobility: light injury speed hook applied`, and the heavy equivalent. Short video at normal gameplay zoom and closer zoom if possible. Crash logs if any.

## Offline tests

```sh
g++ -std=c++17 -O2 tests/test_math.cpp -o test_math && ./test_math
g++ -std=c++17 -O2 tests/test_blood.cpp -o test_blood && ./test_blood
g++ -std=c++17 -O2 -Idk2ml tests/test_replay.cpp src/blood/Replay.cpp -o test_replay && ./test_replay
```

Tests check hit filtering, movement trail spacing at different cadences, no stationary double-paint, pool start/stop after displacement, no pool while moving, growth smoothness/endpoints, pause, hidden/preplaced bodies, ID reset and caps. Texture DDS files decoded successfully and XML parsed. Generator in tools/generate-pools.py (Python, NumPy, Pillow) is optional: final textures are bundled. C++ changed core units syntax-checked on Linux. New tests cover random mix, foot-side alternation, pre-existing injury and no footprints on downed bodies. All 17 DDS files decoded, mip levels verified, templates parsed. Actual Windows Release build/dry run and 0.4.4 in-game integration require user testing. The footprint orientation and scale are not yet visually confirmed in the engine.
