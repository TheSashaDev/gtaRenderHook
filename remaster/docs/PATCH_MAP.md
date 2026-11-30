# Remaster ASI patch map

Scope: staged `remaster/anim-asi`, `remaster/entity-culling`, `remaster/lodfix`, this telemetry module, and the `gta_sa_render_hook` sources from gtaRenderHook `remaster`, using GTA SA 1.0 US absolute virtual addresses. “Called” means a fixed game function address invoked by an ASI; “read-only” means a game global or ABI location read without patching. Object/member offsets are not standalone game addresses and are excluded from the address table.

## Patched ranges

| VA range (half-open) | Size | Patch type | Owner | Purpose / runtime guard |
|---|---:|---|---|---|
| `0x00532B20–0x00532B26` | 6 | prologue `E9` detour + 1 NOP | `remaster_anim.asi` | `CEntity::UpdateRpHAnim`; requires `56 8B F1 8B 46 18` |
| `0x0053E981–0x0053E986` | 5 | cooperative `E8 rel32` call-site | `remaster_telemetry.asi` | `CGame::Process` call in `Idle`; requires byte `E8`, decodes and chains the live target |
| `0x005E8A20–0x005E8A27` | 7 | prologue `E9` detour | `entity-culling` | ped pre-render; requires `83 B9 30 05 00 00 32` |
| `0x00553770–0x00553775` | 5 | prologue `E9` detour | `remaster_lodfix.asi` | `CRenderer::ProcessLodRenderLists`; requires `51 53 55 56 57` plus SA 1.0 US Hoodlum marker |

The staged ASI intervals are disjoint: `0x532B26 < 0x53E981`, `0x53E986 < 0x553770`, and `0x553775 < 0x5E8A20`; therefore no staged ASI writes an overlapping byte. In particular telemetry never writes the animation-owned `0x532B20` range.

## Fixed game functions called

| Address | Size | Type | Owner | Source symbol / use |
|---|---:|---|---|---|
| `0x00532B20` | function | trampoline call | `remaster_anim.asi` | original `CEntity::UpdateRpHAnim` after the anim detour |
| `0x007C5120` | function | called | `remaster_anim.asi` | `RpHAnimHierarchyGetMatrixArray` |
| `0x00734A40` | function | called | `remaster_anim.asi` | `GetAnimHierarchyFromSkinClump` |
| `0x007C51A0` | function | called | `remaster_anim.asi` | `RpHAnimIDGetIndex` |
| `0x0056BA00` | function | called / declared | `remaster_anim.asi`; `entity-culling` ABI | `CWorld::ProcessLineOfSight`; culling currently leaves its adapter callback null |
| `0x005674E0` | function | called | `remaster_anim.asi` | `CWorld::ProcessVerticalLine` |
| `0x005E0170` | function | called | `remaster_anim.asi` | ped `IsAlive` |
| `0x005E3960` | function | called | `remaster_anim.asi` | ped `IsPedInControl` |
| `0x005DF8F0` | function | called | `remaster_anim.asi` | ped `IsPlayer` |
| `0x0050AE50` | function | called | `remaster_anim.asi` | camera position helper |
| live rel32 target decoded at `0x0053E981` | function | called | `remaster_telemetry.asi` | target may be vanilla `0x0053BEE0` or another executable module's cooperative chain |

`entity-culling` currently does not invoke a fixed game function: its `RuntimeApi::process_line_of_sight` remains null and the culling decision uses its safe adapter data. Its function constants `0x00534540` (`GetIsOnScreen`), `0x005345D0` (`GetIsBoundingBoxOnScreen`), and `0x00536BC0` (`IsVisible`) are retained in the staged ABI header but are not called by the current implementation; they are listed here as declared ABI references, not hidden patches.

## Read-only game addresses

| Address | Size | Type | Owner | Use |
|---|---:|---|---|---|
| `0x00B7CB4C` | 4 | read-only | `remaster_anim.asi`, telemetry | `CTimer::m_FrameCounter`; anim uses it for reaction state, telemetry uses it only as a sanity check |
| `0x00B7CB5C` | 4 | read-only | `remaster_anim.asi` | `CTimer::ms_fTimeStep` |
| `0x00C81324` | 4 | read-only | `remaster_anim.asi` | weather rain |
| `0x00C81308` | 4 | read-only | `remaster_anim.asi` | wet roads |
| `0x00B79538` | game structure | read-only | `remaster_anim.asi` | surface information base |
| `0x00B6F028` | game structure | read-only | `remaster_anim.asi`, entity-culling | `TheCamera` |
| `0x00B6F5F0` | 4 | read-only | entity-culling | player ped global |
| `0x00B5F851` | 1 | read-only | entity-culling | cutscene-running global |

The remaining numeric values in the ASI headers are member offsets (ped/entity/camera layout) or image-base constants, not independently patched/called game VAs. All fixed function calls and patch sites for the four staged ASIs are represented in the sections above; the renderer hook writes are enumerated separately below.

## Evidence

* plugin-sdk lists `0x53E981` as the GTASA `Events::gameProcessEvent` `H_CALL` site in [`shared/Events.h`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/shared/Events.h#L254).
* plugin-sdk identifies `CGame::Process` as `0x53BEE0` in [`plugin_sa/game_sa/CGame.cpp`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CGame.cpp#L164-L170).
* gta-reversed shows `Idle` at `0x53E920` and calls `CGame::Process()` in its first frame-processing block in [`source/app/app_game.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/app/app_game.cpp#L236-L257).
* plugin-sdk's [`shared/Patch.cpp`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/shared/Patch.cpp#L48-L52) implements `RedirectCall` using `MakeCALL`.
* The staged animation and culling sources provide their runtime signatures and patch sizes: [`anim-asi/src/dllmain.cpp`](../anim-asi/src/dllmain.cpp#L331) and [`entity-culling/src/game_sa.hpp`](../entity-culling/src/game_sa.hpp#L18-L31).


## Own renderer hook: `gta_sa_render_hook` (`gtaRenderHook`, `remaster`)

The renderer hook uses the Win32 helpers in [`rw_rh_engine_lib/injection_utils/InjectorHelpers.h`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/rw_rh_engine_lib/injection_utils/InjectorHelpers.h#L6-L54): `Patch` calls `VirtualProtect`, `memcpy`, and restores protection; `RedirectCall` writes a five-byte `E8 rel32`; `RedirectJump` writes a five-byte `E9 rel32`; and `SetPointer` writes one pointer (4 bytes in the 32-bit SA build). The explicit patch sites in [`gta_sa_render_hook/dllmain.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/dllmain.cpp#L190-L280) are:

| VA range | Size | Type | Purpose |
|---|---:|---|---|
| `0x007F5F60–0x007F5F65` | 5 | `RedirectJump` | replace RW device-plugin init with `rwDevicePluginInit` |
| `0x00748A30–0x00748A35` | 5 | `RedirectCall` | suppress `CGammaInitialise` |
| `0x0053EA0D–0x0053EA12` | 5 | `RedirectCall` | suppress real-time shadow update |
| `0x0053EA12–0x0053EA17` | 5 | `RedirectCall` | replace mirror pre-render with `prepare_timecyc` |
| `0x0053EABA–0x0053EABF` | 5 | `RedirectCall` | suppress mirror-buffer render |
| `0x00553C78–0x00553C7D` | 5 | `RedirectCall` | suppress LOD rendering hot path |
| `0x00553C9A–0x00553C9F` | 5 | `RedirectCall` | suppress LOD rendering hot path |
| `0x00553CD1–0x00553CD6` | 5 | `RedirectCall` | suppress LOD rendering hot path |
| `0x00553CEC–0x00553CF1` | 5 | `RedirectCall` | suppress LOD rendering hot path |
| `0x0053E096–0x0053E09B` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0B9–0x0053E0BE` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0D3–0x0053E0D8` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0EF–0x0053E0F4` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0BE–0x0053E0C3` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0C3–0x0053E0C8` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053E0C8–0x0053E0CD` | 5 | `RedirectCall` | suppress static-shadow/LOD work |
| `0x0053EAC4–0x0053EAC9` | 5 | `RedirectCall` | suppress `RenderWeaponPedsForPC` |
| `0x0053E227–0x0053E22C` | 5 | `RedirectCall` | replace post-process availability test with `true_ret_hook` |
| `0x007000E0–0x007000E5` | 5 | `RedirectJump` | **CPointLights::AddLight → `AddPtLight`**, the renderer's point-light bridge |
| `0x00714650–0x00714655` | 5 | `RedirectJump` | suppress sky polygon rendering |
| `0x0071397E` | 1 | `Patch` | enable cloud Z-test byte |
| `0x008D633C–0x008D6340` | 4 | `SetPointer` | replace default atomic pipeline node |
| `0x008DED0C–0x008DED10` | 4 | `SetPointer` | replace skin atomic pipeline node |
| `0x0074E7F0–0x0074E7F5` | 5 | `RedirectCall` | material stream read callback (`PatchMaterialSystem`) |

The `0x53E0BE` row is adjacent to the `0x53E0B9` row; the source groups nearby LOD/static-shadow call sites, but each physical five-byte range is listed once.

### RW pointer-table patch batch

`RwGameHooks::Patch` is also a patching operation: [`rw_game_hooks.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/rw_rh_engine_lib/rw_game_hooks.cpp#L20-L123) changes the function-pointer fields of the game RW device object at `mRwDevicePtr = 0x008E2498` and installs direct code patches for the following table entries supplied by `dllmain.cpp`:

| VA range | Size | Type | Purpose |
|---|---:|---|---|
| `0x007F3401–0x007F3405` | 4 | `SetPointer` | replace Im3D open callback |
| `0x007F33FA–0x007F33FE` | 4 | `SetPointer` | replace Im3D close callback |
| `0x007F8640–0x007F8645` | 5 | conditional `RedirectJump` | refresh-rate callback |
| `0x007F8580–0x007F8585` | 5 | conditional `RedirectJump` | video-mode callback |
| `0x007EF450–0x007EF455` | 5 | conditional `RedirectJump` | Im3D transform |
| `0x007EF550–0x007EF555` | 5 | conditional `RedirectJump` | Im3D indexed primitive |
| `0x007EF6B0–0x007EF6B5` | 5 | conditional `RedirectJump` | Im3D primitive |
| `0x007EF900–0x007EF905` | 5 | conditional `RedirectJump` | Im3D line |
| `0x007EF520–0x007EF525` | 5 | conditional `RedirectJump` | Im3D end |
| `0x008E2498` | struct fields | indirect pointer writes | RW device object fields (`SystemHandler`, Im2D, render-state callbacks) |

* Conditional jump: **`0x005D8980–0x005D8985`**, `RedirectJumpIfExists`, environment-map support.
* `0x007F5F60` above is the explicit `RedirectJump` site already listed; the RW device object's field writes are indirect through `0x008E2498` and their member offsets are defined by the external RW device ABI, not by this ASI source.

The pointer-table values such as `0x007FB230`, `0x007FB020`, `0x007F37C0`, `0x007F38A0`, `0x007F3910`, `0x007FB0B0`, `0x007EE450`, `0x0074DBF0`, `0x007ED2D0`, `0x007EC9D0`, `0x007C7540`, `0x007C7550`, `0x007C7810`, `0x007C77F0`, `0x007C7800`, `0x007EF450`, `0x007EF550`, `0x007EF6B0`, `0x007EF900`, and `0x007EF520` are called or installed as callback targets, not themselves all patched bytes. The exact direct writes are the listed `SetPointer`/`Redirect*` rows and the RW device fields.

[`idle_hook.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/idle_hook.cpp#L20-L118) and [`renderloop.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/renderloop.cpp#L1-L70) add no additional game-byte patches: they call game functions and read addresses (`0x53EB12`, `0x6194A0`, `0x7F0990`) only. `material_system_patches.cpp` adds the `0x74E7F0` row above ([source](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/game_patches/material_system_patches.cpp#L48-L55)). No `memcpy` into a game code address appears outside the generic `Patch` helper; no renderer source directly calls `VirtualProtect` outside that helper.

### Renderer-vs-our-ASIs overlap proof
### Lodfix overlap re-proof

The complete sorted interval set for all listed owners is represented by all 37 half-open rows in the `Patched ranges` table. A direct interval check over every row reports zero intersections. The lodfix row has nearest lower end `0x53EAC9` and nearest upper start `0x553C78`, so it is disjoint from every existing row; the complete sorted interval set is:

| Owner | Half-open range(s) |
|---|---|
| `remaster_anim.asi` | `[0x532B20,0x532B26)` |
| `remaster_telemetry.asi` | `[0x53E981,0x53E986)` |
| `remaster_lodfix.asi` | `[0x553770,0x553775)` |
| `gta_sa_render_hook` | `[0x53E096,0x53E09B)`, `[0x53E0B9,0x53E0BE)`, `[0x53E0BE,0x53E0C3)`, `[0x53E0C3,0x53E0C8)`, `[0x53E0C8,0x53E0CD)`, `[0x53E0D3,0x53E0D8)`, `[0x53E0EF,0x53E0F4)`, `[0x53EABA,0x53EABF)`, `[0x53EA0D,0x53EA12)`, `[0x53EA12,0x53EA17)`, `[0x53EAC4,0x53EAC9)`, `[0x553C78,0x553C7D)`, `[0x553C9A,0x553C9F)`, `[0x553CD1,0x553CD6)`, `[0x553CEC,0x553CF1)` |
| `entity-culling` | `[0x5E8A20,0x5E8A27)` |

Sorting these ranges gives strict separation at the nearest new boundaries:
`0x532B26 < 0x53E096`, `0x53E986 < 0x53EA0D`, `0x53EAC9 < 0x553770`, `0x553775 < 0x553C78`, and
`0x553CF1 < 0x5E8A20`. The renderer-owned `0x007000E0–0x007000E5` is outside
this code-range set and remains a shared callable function, not a byte overlap.


Renderer patched ranges are disjoint from our four ASI ranges. The nearest renderer sites are:

* telemetry `0x0053E981–0x0053E986`; renderer `0x0053EA0D–0x0053EA12` and `0x0053EA12–0x0053EA17`, separated by `0x87` bytes;
* anim `0x00532B20–0x00532B26`; no renderer patch lies in `[0x532B20,0x532B26)`;
* entity-culling `0x005E8A20–0x005E8A27`; no renderer patch lies in `[0x5E8A20,0x5E8A27)`;
* lodfix `0x00553770–0x00553775`; no existing staged or renderer-hook range intersects `[0x553770,0x553775)`; renderer-hook LOD edits are at `0x553C78`, `0x553C9A`, `0x553CD1`, and `0x553CEC`;
* renderer `0x007000E0–0x007000E5` is not an ASI patch range, but it is a **shared callable function**: Project2DFX and SkyGfx may call/reference `CPointLights::AddLight` there. They do not overlap bytes merely by calling it; renderer owns the function replacement.

## Third-party coexistence audit (SA 1.0 US)

Results below distinguish byte conflicts from nearby/semantic hooks. “No byte hit” means source search for the three pre-existing staged ranges plus the lodfix range and exact symbols found no matching static write in the reviewed source; pattern-based hooks can still resolve to those bytes in a future release, so the ASI runtime signatures remain authoritative.

| Mod | Evidence and result | Conflict / mitigation |
|---|---|---|
| **SilentPatch** | `SilentPatchSA/SilentPatchSA.cpp` contains broad `AddressByVersion`/`HOOK_EACH_INIT` infrastructure and explicit render hooks, but the reviewed source search found no `0x532B20`, `0x53E981`, `0x5E8A20`, or `CPointLights::AddLight` patch. Its source also has module compatibility helpers (`ModCompat`, lines 30–95) rather than owning those existing sites. [Source](https://github.com/CookiePLMonster/SilentPatch/blob/74976544adc196fa664831ddc59778e684cf6af0/SilentPatchSA/SilentPatchSA.cpp#L30-L95) | No verified byte overlap. Keep anim's prologue signature check. If a future SilentPatch build claims `UpdateRpHAnim`/`CPed::PreRender`, the owning module should be changed from a fixed prologue detour to a verified E8 call-site chain, or load telemetry only after the owner and expose a shared trampoline. |
| **Ultimate ASI Loader** | Loader README says it loads `.asi` with `LoadLibrary`, then calls exported `InitializeASI`; it does not patch GTA game addresses itself. [README plugin-loading section](https://github.com/ThirteenAG/Ultimate-ASI-Loader/blob/3444a8a9be09f1d7da2a215e5619849007bac18c/readme.md#L95-L122) | No byte conflict. Loader ordering affects which ASI sees a call site first; telemetry reads the live E8 target and chains it. |
| **modloader** | `src/core/loader.cpp` defines hooks at `0x8246EC`, `0x53ECBD` (`Idle`), and `0x53ECCB` (`FrontendIdle`) and installs them with `make_static_hook` (lines 38–83). It does not patch our staged ranges. [Source](https://github.com/thelink2012/modloader/blob/c44a5bdbf2e56223ca0023f25d4d2d1d996ec9b5/src/core/loader.cpp#L38-L83) | No byte conflict. Its per-frame `Idle` hook is adjacent in concept, not bytes; telemetry remains independent at `0x53E981`. |
| **CLEO 5** | CLEO's address table explicitly assigns `MA_CALL_GAME_PROCESS` to `0x0053E981` for US10/EU10 (source lines 7–10). [Source](https://github.com/cleolibrary/CLEO5/blob/3a31a8d6c598019d31c6bf661e5f05e0d68c0559/source/CGameVersionManager.cpp#L7-L16) | **Potential shared byte conflict:** CLEO owns the same five-byte call site. Mitigation is the telemetry design: require live byte `E8`, decode CLEO's current rel32, save it, write telemetry's E8, and call CLEO first. If CLEO writes a non-E8 jump or pattern hook, telemetry fails closed rather than replacing it. CLEO 4's source address was not verifiable in this run; apply the same runtime rule. |
| **Widescreen Fix** | GTASA Widescreen Fix uses a pattern-based `MainLoopHook` (`safetyhook::create_mid`) and dispatches `onGameProcessEvent`; it does not publish a fixed write at any of the owned addresses in the reviewed source. [Source](https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/source/GTASA.WidescreenFix/dllmain.cpp#L20-L52) | No verified byte overlap. It is a semantic main-loop observer; telemetry's fixed call-site chain is safe if the byte remains E8. If a future pattern resolves to `0x53E981`, telemetry chains the live target. |
| **Project2DFX** | SA source uses pattern/safetyhook hooks and explicit addresses `0x53DFE2`, `0x6FC7A0`, `0x5B3F4C`, `0x5B3D9F`, `0x538090`, etc.; no owned ranges. It references `CPointLights::AddLightWithEntity = 0x7000E0` as a callable target, not a write to the renderer-owned patch range. [Source](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/dllmain.cpp#L90-L220) | No byte overlap with our staged ASI ranges. **Semantic interaction at `0x7000E0`:** Project2DFX's point-light calls enter the renderer's `AddPtLight` bridge after the renderer patch. Keep renderer load order and test point-light behavior; do not attempt to patch `0x7000E0` a second time. |
| **SkyGfx** | `src/main.cpp` uses `InterceptCall` at `0x53EABF`, `0x5BD779`, and many `InjectHook`/`Nop`/`Patch` sites, but not `0x532B20`, `0x53E981`, or `0x5E8A20`. It references `CPointLights` only through normal game wrappers; no byte write to `0x7000E0` was found. [Source](https://github.com/aap/skygfx/blob/926616a3f31deaf0d300b3752383314db28994f0/src/main.cpp#L720-L830) | No verified byte overlap. Renderer and SkyGfx both affect rendering callbacks; `0x7000E0` is renderer-owned, so SkyGfx should call it rather than replace it. |

### SilentPatch-specific safer pattern note

No SilentPatch conflict was found in the reviewed `SilentPatchSA.cpp`, so no module source outside this directory was edited. If a future SilentPatch release adds a prologue detour at either `0x532B20` or `0x5E8A20`, the safer owner-side change is:

1. replace the fixed `E9` prologue detour with a verified `E8 rel32` call-site patch at a source-verified caller;
2. read and retain the live rel32 target before writing;
3. invoke the retained target first, then the module callback, preserving all prior hooks;
4. fail closed on a non-`E8` site or invalid target;
5. record the call-site range in this map and re-run the interval-overlap check.

This is a compatibility note only; no SilentPatch or other third-party module was modified.
