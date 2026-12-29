# 0.5.3 regional contact plans and manual retriggers
Log 8 confirms all 4 clips started after F9 rebinding; NeckKnee/Roll
global strength mostly .01-.04. Regional curves with parent-first planning,
interpolated easing plus exact collision checks. Repeated manual tests on
a previously animated corpse after the previous clip ends; automatic
behavior unchanged. Replay v4 stores region curves and time-ordered repeats;
v1/v2/v3 decode preserved. Portable synthetic tests pass safety and
increased motion, backward compatibility, repeat seek and overlapping-event
rejection. Euphoria bridge v2 unchanged. In-game visual result unverified.

# 0.5.2 smoothing update
User reported all clips worked, clipping improved, intermittent jerk.
Log 7 confirmed severe instantaneous collision limit (Flail .92 -> .19).
Precompute 30 Hz safe strength curve with stricter margin, erosion/lookahead,
weighted smoothing and interpolated playback. Five-tap quaternion filter.
Retain runtime clearance fallback, new emergency clamp telemetry.
Replay v3 adds strength curve, v1/v2 records retain original motion mode.
Synthetic 8-ms samples: peak strength change .771 -> .064, total variation
11.452 -> 6.400; zero emergency clamps and all sampled contacts safe.
EWBS-only update possible because bridge v2 is unchanged. Native Windows
runtime still requires user testing.

# 0.5.1 four-clip integration

User confirmed 0.5.0 manual/automatic playback. dk2ml(6).log confirms events
saved, not replay visuals. Four retargeted KHM and generated local rotation
tracks, exact original settled-pose anchoring, weighted pose selection,
deterministic collision backoff from static contact planes, v2 bridge and
replay payload with v1 decode. Manual F8 cycles clips across successful
tests. Actual game visuals and MSVC link remain unverified; static plane
constraints approximate geometry and can suppress motion. No blood
behavior changes. Author metadata updated to Caught_You_Lackin/BET.

# 0.5.0 experimental post-death animation

User approved staged implementation. GroundPain first; retargeted actual supplied FBX via Blender, exact 44 native animation tracks, 251 frames. Additive playback bridge calls Euphoria WriteGlobals after original ragdoll pose; PDB TPI confirms Human_Template::type is eHumanType, HUMAN_BADGUY, optional lookups. No existing blood controller changes. 0–100% slider, manual F8, enemy-only open-ground check; replay versioned bounded event records and game-time reconstruction. Portable tests and adapter syntax checks passed. Windows runtime unverified. Remaining clips and tuning deferred until visual test.

# EWBS development checkpoint — 0.4.4

## 0.4.4
- User confirmed live pools worked but were absent in replays. Existing plugin explicitly skipped its rendering controller when IsReplaying; native client-only runtime marks are not saved by the game.
- API 3 documented AddReplayData/ReplayWrite/IsReplaying; register stable key ewbs.groundmarks. Record successful cosmetic marks (actual selected art, transform and growth state), not speculative commands. Versioned bounded 44-byte records, strict validation of untrusted playback bytes, separate live/loaded state. No rewinding RNG, native damage hook or server sampling in playback.
- Playback reconciles tracked live cosmetics with the recorded timeline and restores exact smoothstep size or frozen pool; future marks expire through existing safe native timer; seek catchup bounded to eight creation attempts per frame, even if paused. Old replay files with no EWBS data remain unchanged.
- Mock runtime integration tests and serialization tests PASS; existing model/math tests and syntax checks PASS. Native Windows loader/save and actual rewind/restart rendering must be verified in game.

## 0.4.3
- Live dk2ml(5).log (0.4.2): enemy 28 behind wall, client 100/100 HP on damage events at game t=11732/11932, no wound event because hidden. All periodic visible injured counts zero until direct encounter. At t=51925 HP 29/100, footprint effect 6 placed, native renderObjects=1, hidden=0; death t=52063. Nine total trail placements and zero floor/spawn rejects; two working pool animations. This identifies a client visibility/state gate, not a demonstrated renderer error.
- Matching EXE/PDB: `GameServer::Update` RVA 0x312340; native code walks `Human_Server::typeList` at RVA 0x8bdbb8, owner links and common HP/template fields. Bind exact names optionally, no hardcoded addresses at runtime. Copy POD snapshots on server post-hook and consume under mutex; epoch protects map transitions, age check rejects stale data. Local single-player only. Hidden trails toggle default on; hidden pools unchanged; requires matching client entity and valid floor ray. No new gameplay edits.
- Model regressions: concealed server-confirmed injury, repeated authoritative HP loss, disabled hidden trails, hidden death no pool. All C++ tests/syntax checks pass. Native Windows build, server hook and in-game fog rendering unverified.

## 0.4.2
- Report: moving injured enemies not producing visible trails. No new live log supplied, so exact failure stage not confirmed.
- Verified code could suppress tiny hits: minimum damage severity .03 times shortened remaining factor ~.418 is below emission threshold .025, and existing wound prevented injury fallback. Replaced with confirmed injury baseline over full configured duration; later hits refresh. Independent world-root walking path avoids skeleton LOD/pose stalls. Floor validation near feet, visible splat size increased, failed trail requests refunded. No new native symbols or asset changes.
- Added periodic per-unit/aggregate diagnostics and limited native-render telemetry for automatic trail spawns.
- Model tests and syntax checks pass; Windows build and actual rendering need user verification.

## 0.4.1
- Added an integer pool spawn probability slider from 0–100%, persisted to settings.ini, default 100. Pool-only; once per eligible downed episode, with an independent mission-seeded roll. Rejected rolls persist through movement, fog, and unknown injury state; a valid recovery resets the decision. Approved rolls retain floor retries and displacement behavior; 0% blocks all new automatic pools.
- Tests: exact probability endpoints, 50% distribution over 1,000 humans, no repeated roll, revival, zero-percent suppression, existing retry and trail tests. Native slider/build still require in-game validation.

## 0.4.0 additions
- User-supplied 10 pool variants and four individual footprint stamps converted to BC3 with full mip chains. 13 total pool choices, random hash selection, fallback on missing art. Footprints share existing verified BasicEntity init path; only pool handles animate.
- Deterministic random trail selection (40% default); alternating selected foot side, heading from horizontal movement, independent size. No footprints on downed bodies; preexisting visible injuries seed finite bleeding once. Both sides, no team restriction.
- Matched PDB/exe evidence: Human_Server::GetDefaultMoveSpeed at RVA 0x2e38c0, direct call from UpdateMovementSpeed, float return; same common base as Entity_Server. Net_IsCoopGame at RVA 0xb32e0 checks client network participants. All runtime lookup by symbol, not hardcoded address. Optional chained safe hook; atomic settings published from client frame only. No new per-character speed writes. Disabled outside local single-player automatic mode.
- Native body textures already configured by light/heavy injury; Brizfects supplies the same six filenames. No new body decals or forced limp because ground projection and gait assets are not verified for this purpose.
- Portable tests, cross-platform syntax check and DDS/XML validation pass; Windows DLL build, symbol dry run, footprint rendering, visual orientation, actual speed effects require live validation.

## 0.2.2 user-confirmed probe
- Two consecutive missions: BasicEntity Init had renderObjects=1; Decal Init had render2D=1 and nonzero projector AABB. Pool grew from .25 to .833 and both timer deletions were confirmed absent from live list in about 104 ms. User confirmed appearance and removal.
- The Init verification script expected decorated output even for a unique name. Corrected to match symtest's undecorated output.

## 0.3.0
- Existing verified native lifecycle preserved. Automatic pool start/stop and movement-based projected trail logic separated from animation; sample poses at 20 Hz, render pool scale every advancing game frame with a finite smoothstep curve and exact target.
- Three original DDS DXT5 pool variants registered as unique BasicEntity templates using the tested stock puddle mesh. Custom texture paths do not replace any vanilla or Brizfects assets. Optional native ObjectLibrary GetEntity lookup (signature and global checked against PDB/exe) falls back to vanilla when unavailable. Actual custom template loading and appearance are pending game test.
- Trail emission consolidated per human, interpolated by distance along movement, injury-dependent spacing and sizes. Moving wounded or downed bodies leave trails; stationary bodies don't. Downed pools wait for stationary pose; moving away freezes the previous pool rather than moving it.
- Body-attached decals deferred explicitly, existing bone overlay preserved. No gibbing or modifications to damage.
- Portable tests PASS; changed C++ core units Linux syntax check PASS; verified new texture files and XML. Windows Release and new game integration not run here.

## Previous checkpoints

## 0.2.1 result and 0.2.2 fix
- 0.2.1 log: pool runtime id 8016 grew from scale 0.250 to 0.833; physical AABB grew from 0.707 to 2.354 m in X/Z. Trail runtime id 8017 had an all-zero AABB, and both objects had zero 3D render entries. Both remained in the live list after the old destruction call.
- Matched user's executable to PDB by identical RSDS GUID bytes and age 1. This is disassembly evidence, not inference from a function name.
- CreateRuntimeEntity creates an instance, calls XML serialization if requested, assigns ID and links it into m_entities; it does not Init. Multiple native call sites then dispatch the virtual slot at +0x38. The BasicEntity_Client and Decal_Client vtables at this slot resolve to Entity_Client::Init and Decal_Client::Init respectively. The plugin checks the expected resolved target and only invokes that known function once, after placing the entity.
- Entity_Client::Init builds render objects from template; Decal_Client::Init calls the base, initializes atlas projector and sets AABB. Projected decals can use m_pRenderObject2D rather than the 3D render list. Added separate pointer-presence telemetry and a fail-closed check for missing expected render data.
- SetAsGonnaBeDestroyed changes visual/collision state and never sets EF_DELETE_ME. Native Update checks m_timeToAutoDelete, decrements and sets the EF_DELETE_ME bit; GameClient::UpdateEntitites checks this flag to call the destructor. Schedule expiration with the game timer (0 ms) on verified tracked objects; no manual deallocation.
- Retest F6 in the same order. Automatic mode and actual in-game verification remain pending. No game exe, PDB, or disassembly included in source package.

## 0.2.0 in-game probe result
- Plugin loaded cleanly on v116 and all prior required native candidates resolved.
- User video shows vanilla impact splatter and no visible probe marks; log confirms both F6 requests did execute: Blood Scorch Mark at (0.40, 0.02, 5.76), runtime id 23; directional decal at (0.90, 0.02, 5.76), runtime id 24. Both were still present for the third press.
- PDB S_LOCAL records confirm CreateRuntimeEntity(GameClient*, pszTemplate, pSerializeElement, **bClientSideEntity**) and SetAsGonnaBeDestroyed(Entity_Client*, **mark**). 0.2.0 passed false to both. This is a concrete corrected mistake, not yet proof of the sole visibility cause.
- PDB also confirms tinyxml2 XMLDocument size 888 bytes and constructors/methods. Map-style position, rotation, scale are now supplied at creation to allow initialization with the final transform (especially important for decal projection); if XML bindings missing, clientSide=true/null XML is logged as fallback.
- New read-only native telemetry records true scale, origin, bounds, render-object count, fog, flags, auto-delete, continued presence and confirmed cleanup. Probe marks intentionally larger and growth lasts six game seconds for easy visual detection.
- Portable tests and Linux translation-unit syntax check PASS. Windows Release build and current probe NOT RUN here. Do not enable automatic mode until rendering is verified.
- If XML placement is resolved, the first F6 press now tests client-only creation with a serialized transform; second tests directional decal; third marks entities for destruction. Wait seven seconds before second, two seconds before third and two after third.

--- 

## Previous 0.2.0 checkpoint

## Inputs / confirmed evidence
- EWBS Debug 0.1 source tested in game by user; its source and the Modloader v2.0.3 headers/build tooling retained.
- New mission log: Euphoria 1.4.0-dev loads on v116; existing EWBS hooks chain after Euphoria and cinematic director.
- Positive non-shield hit data (valid direction): 55 samples; 51 at relative height 1.469 m, 3 at 1.798 m, one at -0.001 m. 9/51 fixed-height hits have absolute side >= .15 m. This calibrates a configurable heuristic, **not** labeled anatomical ground truth.
- Skeleton check: 54 nodes, all requested names present, leftSign +.371. Existing source reports pose data correctly.
- Game asset definitions: Blood Scorch Mark, Decal Blood Splatter 1–8, Decal Blood Directional 1–4; references only, no asset copying. Brizfects replaces decals.dds and damage textures; native atlas decal names should use whichever atlas the game effectively loads, not verified in game; no duplicate mod assets shipped.
- Current PDB includes the decorated method names used for the runtime spawn/transform/cleanup candidates. Relevant ray fields and approach come from Euphoria findings. Proper symtest remains required.

## Implemented
- Original damage safe hook and read-only skeleton/health overlay preserved.
- Read-only bone-local wound preview and lateral hit classifier, 4 markers per character, 128 total.
- Core blood model: injury-aware severity, decaying bleeding, hit merge, tracked motion/settling, growth and capped trails; no raw damage pointers retained.
- Optional native runtime adapter (floor ray, spawn via native client method, transform, one explicit cleanup probe).
- Diagnostic / single-object probe / automatic experimental modes.
- Client-only effects; no server hooks, health mutation, changes to Euphoria, gibbing or dismemberment.
- New runtime symbols optional: missing required native candidates disable native modes, not the working debug overlay.
- No speculative server hooks, hardcoded game memory addresses, or modifications to Modloader headers.

## Tests
- Portable model tests: PASS (merge, shield/zero hits, growth, pause, moving corpse, hidden/preplaced bodies, identity reset, failed spawn retries, caps).
- Original math tests: PASS.
- Linux-host compile syntax check with local temporary WinAPI declarations: PASS.
- Windows DLL build / official symtest / in-game validation: NOT RUN. No Windows toolchain or running game here.

## Remaining
1. Run official name/layout checks, Release build and dry run on user's Windows machine.
2. Probe null XML and false bool assumptions in CreateRuntimeEntity; SetTransform scale behavior; decal rebuild; explicit cleanup semantics; inspect logs.
3. Native automatic pools and trails need tuning based on in-game tests. Wall clipping near pooled blood not yet handled; flat upward-facing ground only. Native rendering uses the existing blood mark placeholder, not a true pool texture. Map-scoped budgets intentionally do not recycle unverified native entities.
4. Actual body-attached visual rendering is not built: magenta markers are only diagnostic anchors. Test native render object or attachment candidate after native ground pipeline is proven. Directional flow over skin and actual blood stream art are not implemented. Ground trails use bone movement and gravity-down ray.
5. Team filtering, multiplayer compatibility, replay rendering, polished custom pool art are not implemented.
