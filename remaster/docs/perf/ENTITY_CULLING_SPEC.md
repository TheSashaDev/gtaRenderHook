# Entity Culling ASI specification (GTA SA 1.0 US)

## Scope and non-goals

This is a **client/render optimisation**. The first release must never alter authoritative world simulation, collision, mission logic, script-visible entity state, or streaming ownership. It may skip expensive render preparation for a ped/vehicle that is definitely outside the camera or occluded. “Tick culling” is a later opt-in mode and is prohibited in missions/network/replay until separately validated.

Target: `gta_sa.exe` 1.0 US, 32-bit. Verify executable hash and hook signatures at startup. All addresses are game-process VAs. Renderer is a separate 64-bit process; only stable POD entity snapshots cross IPC.

## Verified entry points and what is not verified

| Entry point | VA/status | Use |
|---|---:|---|
| `CPed::PreRender()` | `0x5E8A20`, documented by gta-reversed | **Phase-1 hook**. Call cull decision before original; if cull, return without render setup. |
| `CPed::ProcessControl()` | `0x5E8CD0`, documented by gta-reversed | Instrument only in phase 1; **do not early-return**. Optional far tick mode requires separate design. |
| `CEntity::GetIsOnScreen()` | `0x534540`, plugin-sdk/gta-reversed | Conservative frustum broad phase. |
| `CEntity::GetIsBoundingBoxOnScreen()` | `0x5345D0`, plugin-sdk/gta-reversed | Better broad phase for tall/large entities. |
| `CEntity::IsVisible()` | `0x536BC0`, plugin-sdk/plugin docs | Existing visibility/flag check; do not replace. |
| `CRenderer::SetupMapEntityVisibility()` | `0x553F60`, plugin-sdk | Map/building visibility; not the ped/vehicle hook. |
| `CVehicle::PreRender()` overrides | **UNVERIFIED common VA** | Hook each concrete vehicle vtable slot or signature-resolved function. Never guess a common RVA. |
| `CEntity::UpdateAnim()` and its caller | **UNVERIFIED 1.0 US VA** | Only instrument initially. A render-only culler must not suppress this. Resolve with disassembly/signature before any opt-in animation skip. |
| `CWorld::ProcessPedsAfterPreRender()` | name documented, VA not used here | Never globally bypass; it may process state needed after render preparation. |

The source also documents `CEntity::PreRender`/`Render`/`UpdateAnim`, ped/vehicle overrides and `CRenderer::PreRender`, but not every final 1.0 US VA. Signature scanning is mandatory for unverified sites.

## Entity state and hard no-cull rules

Read fields through gta-reversed/plugin-sdk layouts, not guessed offsets. A cull decision is allowed only when `CEntity*` is valid, type is ped or vehicle, and object is in the world. Immediately force **VISIBLE** (call original path) if any rule below is true:

1. **Player:** entity is the local `CPlayerPed` / player pointer (plugin-sdk documents player pointer `0xB6F5F0`) or is the player’s current vehicle; never cull.
2. **Mission/script:** ped `m_nCreatedBy` is `PED_MISSION` or `PED_GAME_MISSION`; any mission/script-owned vehicle, cutscene actor, scripted attachment or entity marked by the integration as mission-critical; never cull. `CPed::IsCreatedByMission()` is preferred over raw enum test.
3. **In vehicle / camera-critical:** ped flag `bInVehicle`; vehicle containing player, first-person vehicle (`CRenderer::m_pFirstPersonVehicle`), camera target, passenger/driver whose animation is gameplay-visible; never cull.
4. **Recently damaged/physics active:** `m_bRenderDamaged`; `CPhysical` has contact/collision/stuck/safe-position state; entity with collision processed, contact forces, nonzero velocity/angular velocity, on fire/exploding, ragdoll/fall/jump/landing, or damage timestamp inside configurable grace (default 500 ms); never cull.
5. **Gameplay visibility:** aiming/shooting/talking/phone/weapon muzzle effects, wanted/police event, radar/blip/name-tag target, interactable pickup/door, audible/AI target selected by player, attached entity; never cull.
6. **Transitions:** loading, teleport, area/interior transition, fade/cutscene/replay, camera mode change, entity newly spawned/streamed/LOD transition, or culler cache older than timeout; never cull.
7. **Unknown state:** missing snapshot, pointer validation failure, invalid model/clump, unsupported vehicle class, plugin-owned/custom entity, or any hook conflict; fail open and call original.

`m_bIsVisible` is an engine flag, not proof of camera line-of-sight. `m_bStreamingDontDelete`, `m_bDontStream`, `m_bIsStatic`, and `m_bIsBIGBuilding` must not be repurposed as culling flags. Never clear `m_bIsVisible` to hide an entity: this can affect streaming, scripts and later passes. The hook returns early only for this mod’s render-preparation path and keeps the entity’s game flags unchanged.

## Candidate set and update cadence

At `CPed::PreRender` (and vehicle concrete PreRender), create/read a small immutable snapshot:

```text
entity_id/pointer generation; type; model id; world position;
world-space conservative bounds (radius + height); velocity;
flags; mission/player/in-vehicle/physics/damaged bits;
frame counter; camera generation; interior/area.
```

The main thread owns pointer reads and copies snapshots into a double-buffer. Worker reads **only** snapshots and a read-only spatial/occluder representation. It must not call RenderWare, game allocators, AI, collision, or methods on live objects.

Recompute candidates every 2–4 frames (or every 50–100 ms), immediately on camera teleport/large heading/FOV change. Keep a bounded list (e.g. 4096 entities, configurable) and fail open when full. Hysteresis/cache:

* newly seen/unknown: VISIBLE;
* require 2 consecutive visible results before making a candidate cullable;
* require 3 consecutive occluded results (or 100–150 ms stable occlusion) to cull;
* if cache age > 150 ms for near entities / > 300 ms for far entities, VISIBLE;
* a single safety event invalidates cache entry and gives 500 ms grace.

## Visibility test

### 1. Distance and frustum (main-thread-safe broad phase)

Use camera snapshot and conservative sphere/AABB bounds. First reject only if outside far clip plus radius. Then call existing `GetIsOnScreen` or `GetIsBoundingBoxOnScreen` where safe. For a cull result, require both the conservative math frustum test and the engine helper to agree. If either says visible/unknown, keep visible. This avoids changing SA’s existing LOD/visibility lists.

Suggested distance bands (tune via telemetry, not hard-code):

* near (`d < 35 m`): never occlusion-cull; frustum-only may cull behind camera;
* mid (`35–120 m`): async occlusion allowed for non-critical entities;
* far (`>120 m` and inside far clip): distance policy may skip expensive PreRender only if not LOD/streaming transition and not on a safety list.

Do not use arbitrary distance to cull mission peds, vehicle occupants, active physics or a player target.

### 2. Optional occlusion raycast / path test (worker)

Use a renderer-owned static occlusion representation built from immutable world/RenderWare proxy AABBs or a depth-pyramid generated by the existing GPU-culling module. Do **not** call `CWorld::ProcessLineOfSight` or mutate game collision from worker. If only game collision is available, queue a main-thread ray request and treat pending as visible.

For each entity, test 3–5 points: feet, pelvis/center, head, and left/right bounds for large vehicles. Cast from camera origin to points. Entity is **OCCLUDED** only if all required points are blocked by an occluder at a depth strictly before the target, with epsilon for numerical error. One visible point means VISIBLE. A depth-pyramid result must include mip selection, conservative min/max depth rule and camera generation; stale generation means UNKNOWN.

Transparent materials, alpha-test foliage, particles, coronas, mirrors, portals, water and glass are non-occluders unless explicitly classified by renderer. Interiors must use area/portal restrictions; if portal state is unknown, visible.

### 3. Result application

At PreRender hook:

```text
if (!valid || safety_forces_visible(e)) return call_original(e);
result = cache.lookup(e.id, e.generation, camera_generation);
if (result != CULLED) return call_original(e);
if (result.age > max_age || result.confidence < threshold) return call_original(e);
mark telemetry.culled_render_prep++;
mod_state.submitted_this_frame = false; // reset only mod-owned state
return; // only from this PreRender hook
```

At frame start clear the mod-owned submission bit for every snapshot. The cull path must not leave a prior-frame submission/lighting decision latched, and must never set/clear engine bits such as `m_bImBeingRendered` or `m_bIsVisible`; if a future hook proves that original `PreRender` performs required housekeeping, split that housekeeping into a validated minimal call rather than writing flags blindly. The implementation must not set `m_bIsVisible=false`, remove entities from world lists, delete RenderWare objects, alter `CStreaming`, or suppress `CWorld::ProcessPedsAfterPreRender`.

## Optional animation/tick mode (disabled by default)

Skipping `CPed::UpdateAnim`/vehicle animation for a hidden object can save CPU but risks stale bones, collision/attachment transforms, weapon/vehicle effects and mission state. Before enabling:

* resolve the exact caller and instruction boundary by signature/disassembly (**currently UNVERIFIED**);
* gate to non-mission, non-player, non-vehicle-occupant, no physics/contact/damage, no attachment, no AI target, no audio/weapon/effect, and far distance;
* advance at a reduced fixed cadence rather than indefinitely freezing (`UpdateAnim` at least every 2–4 frames, and immediately on visibility/safety event);
* call original once before reappearing and invalidate skin/bone/RenderWare caches;
* record and compare pose/bounds/velocity before and after;
* rollback on any animation, collision, script, mission or visual regression.

Never early-return from `CPed::ProcessControl` merely because the ped is hidden. `ProcessControl` includes gameplay/AI/collision state, unlike Minecraft’s client-only tick distinction.

## Vehicle-specific safety

For vehicles, preserve wheel/physics/collision and all occupants. A vehicle with any ped inside is visible. A vehicle can be render-culled only when stationary/no contact/no damage/no siren/light/camera dependency and outside near range. Do not cull `PreRenderDriverAndPassengers` independently if the vehicle is visible. Concrete classes (`CAutomobile`, `CBike`, `CBoat`, `CHeli`, `CPlane`, `CTrailer`, etc.) override render/control methods; use vtable/signature resolution per class.

## Hook installation and conflict handling

1. Check PE hash/version; scan expected function prologue; refuse to install if mismatch.
2. Detect SilentPatch/OLA/fastman92/Improved Streaming and log versions/config. Do not patch their limit/streaming hooks.
3. Install a trampoline at `CPed::PreRender` first. Use thread-local recursion guard; call original exactly once on all fail-open branches.
4. Resolve vehicle `PreRender` vtable slots by RTTI/class construction or validated signatures; no hard-coded unverified VA.
5. Keep worker lifecycle bounded: start after world/render init; stop/join before world teardown; discard snapshots on generation change.
6. IPC renderer culling is advisory; game process must still fail open if renderer process is late/unavailable.

## Telemetry and acceptance tests

Counters/measurements per frame:

```text
ped/vehicle candidates; frustum rejects; engine-helper rejects;
async visible/occluded/unknown; applied culled; safety-forced visible;
cache age/confidence; PreRender calls/time; UpdateAnim time;
false-negative reports; stream/LOD transitions; draw calls/instances.
```

Capture p50/p95/p99 CPU frame and `PreRender`/animation timings. Test:

1. player alone and player vehicle/first-person;
2. dense traffic and crowds;
3. mission with scripted peds and cutscene;
4. interior behind walls/doors/glass/stairs;
5. pedestrians recently hit, ragdolls, on fire and in vehicles;
6. Project2DFX/LOD horizon and super-LOD transitions;
7. procobj vegetation/foliage and alpha materials;
8. teleport/interior/fade/camera cuts;
9. streaming fly-through and memory pressure;
10. 30-minute soak with SilentPatch + exactly one limit adjuster.

Acceptance: zero mission/script failures, physics/collision divergence, crashes/deadlocks, permanent pop-in, or RenderWare corruption; visual false-negative rate must be zero in safety classes and bounded/observable elsewhere. Ship render-only mode first, with hotkey/config kill switch and automatic fail-open on telemetry anomalies.

## Sources

* [gta-reversed CPed](https://gta-reversed.github.io/gta-reversed/classCPed.html)
* [gta-reversed CEntity](https://gta-reversed.github.io/gta-reversed/classCEntity.html)
* [gta-reversed Entity.h](https://gta-reversed.github.io/gta-reversed/Entity_8h_source.html)
* [gta-reversed CVehicle](https://gta-reversed.github.io/gta-reversed/classCVehicle.html)
* [gta-reversed CWorld](https://gta-reversed.github.io/gta-reversed/classCWorld.html)
* [plugin-sdk CEntity addresses](https://ishlun.github.io/d0/dcd/plugin__sa_2game__sa_2_c_entity_8cpp_source.html)
* [plugin-sdk CRenderer limits/addresses](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CRenderer.cpp)
* [Entity Culling upstream](https://github.com/tr7zw/EntityCulling/blob/main/README.md)

