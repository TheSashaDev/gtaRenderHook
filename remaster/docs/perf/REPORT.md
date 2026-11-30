# GTA San Andreas Remaster Mod: optimisation mapping (PC 1.0 US)

**Статус исследования.** Целевая игра — `gta_sa.exe` 1.0 US (32-bit, RenderWare); рендерер — fork gtaRenderHook в отдельном 64-bit процессе. Адреса ниже — VA для 1.0 US; они относятся к game process и не являются адресами renderer process. `gta-reversed` и plugin-sdk — primary/near-primary reverse-engineering sources. Там, где адрес не опубликован в документации, это помечено **UNVERIFIED**; не следует применять byte patch без проверки сигнатуры/MD5.

## Executive summary / top-10 findings

1. Самый безопасный SA-аналог Sodium/Entity Culling — не менять simulation, а отбрасывать `PreRender`/RenderWare setup для непросматриваемых ped/vehicle. `CPed::PreRender` имеет адрес `0x5E8A20`; `CPed::ProcessControl` — `0x5E8CD0`; culling hook должен стоять только на render path.
2. У SA уже есть frustum/visibility helpers: `CEntity::GetIsOnScreen` `0x534540`, `GetIsBoundingBoxOnScreen` `0x5345D0`, `IsVisible` `0x536BC0`. Новое — temporal async occlusion cache, не повторная реализация этих проверок.
3. `CRenderer` — жёсткие массивы: invisible 150, visible entities 1000, LOD 1000, super-LOD 50 (`0xB745D8`, `0xB748F8`, `0xB75898`, counters `0xB7683C/40/44/38`). Limit Adjuster уже расширяет их; новый culler не должен конкурировать с этим.
4. SA streaming уже имеет два channel (`ms_channel` `0x8E4A60`), по 16 model slots в каждом и 32 IMG handles. Асинхронный disk read существует; безопасная работа — не новый reader, а очередь/приоритизация/telemetry вокруг `CStreaming::LoadAllRequestedModels` `0x40EA10`.
5. Streaming memory — engine-wide accounting/GC, исходно 50 MB и 32-bit address-space-sensitive. OLA/fastman92/Improved Streaming/Streaming Memory Fix уже меняют лимиты и поведение; не дублировать их.
6. FerriteCore-style dedup в 64-bit renderer process безопаснее, чем в game process: canonicalise immutable decoded texture/model payloads, не raw `RwTexture*` pointers. Lifetime/refcount и animation/remap keys обязательны.
7. Sodium chunk meshing/compact vertices не переносится буквально: SA уже отдаёт RenderWare atomics/clumps, а renderer fork контролирует Vulkan. Переносим принцип: stable material keys, compact instance records, indirect/multi-draw; GPU-culling module уже существует.
8. Mesh shaders (Nvidium) нельзя делать базовым путём: Nvidium требует NVIDIA-specific extensions; RTX 3060 — да, RX 6600 — нет. Vulkan fallback (compute/indirect) обязателен.
9. LOD (Distant Horizons/Voxy) в SA применим к buildings/terrain, но Bobby-подобный cache не создаёт geometry; Project2DFX уже расширяет view distance/LOD coronas. Сначала стабилизировать renderer-side coarse LOD, затем экспериментировать с distant terrain.
10. Основной измеряемый бюджет при ~13 ms GPU — CPU visibility/streaming stalls и draw-call/descriptor overhead. Frame-time telemetry важнее среднего FPS: p50/p95/p99, cull false-negative/false-positive, stream queue latency, GPU pass timestamps.

## 1. Minecraft optimisation mods: что именно брать

Числа ниже — author/community-reported, не обещание для SA. Если upstream не публикует reproducible number, это прямо указано.

| Mod | 1–3 core ideas | Claimed/measured gains and qualification |
|---|---|---|
| **Sodium** | (1) region/section asynchronous mesh build; (2) compact vertex format (current `CompactChunkVertex` is 20 bytes in source docs); (3) batched region command buffers/multi-draw, frustum + graph occlusion, special translucent sorting. | Current README calls out FPS and micro-stutter improvements but gives no universal number. A Sodium 0.8.12 release claims “up to +115%” world-render performance on some computers; this is version/scene/hardware-specific. Primary: [README](https://github.com/CaffeineMC/sodium/), [renderer source](https://github.com/CaffeineMC/sodium/blob/ed6c1afe/common/src/main/java/net/caffeinemc/mods/sodium/client/render/chunk/DefaultChunkRenderer.java), [release claim](https://github.com/CaffeineMC/sodium/releases/tag/mc1.21.1-0.8.12). |
| **Lithium** | Vanilla-parity logic substitutions: cheaper collision/shape paths, packed/indexed scheduled ticks, entity ticking and AI hot-path reductions. Independent mixins can be disabled. | README claims broad performance without mechanics change; no single authoritative FPS number. A GitHub issue reports a user doubling/tripling FPS, not a controlled upstream benchmark. Tick scheduler docs claim significantly reduced CPU usage with many scheduled ticks. [README](https://github.com/CaffeineMC/lithium/), [config wiki](https://github.com/CaffeineMC/lithium/wiki/Configuration-File/de4c34c9b0fbb442d7b13952d3353fa176716763). |
| **Starlight / ScalableLux** | Replace light engine data structures/propagation; reduce global hash/copy-on-write overhead; optionally parallelise light updates. | ScalableLux README states base Starlight is “100% faster than vanilla” and scales beyond 24 threads in its intended high-generation workload; Starlight technical notes warn client absolute time may be too small to affect FPS. [Starlight](https://github.com/PaperMC/Starlight/), [ScalableLux README](https://github.com/RelativityMC/ScalableLux), [technical details](https://github.com/RelativityMC/ScalableLux/blob/ver/26.1.0/TECHNICAL_DETAILS.md). |
| **FerriteCore** | Deduplicate immutable state/model structures; avoid retained Optional/lambda/object graphs; compact maps/registries. | Primary summary reports **100 MB saved** for one Optional/lambda case in an old ForgeCraft instance, with zero/negative CPU impact; results are pack/version-specific. [summary](https://github.com/malte0811/FerriteCore/blob/main/summary.md). |
| **Entity Culling** | Async CPU line-of-sight/path tracing; cache visibility every few ticks; optionally skip client entity ticks while preserving server simulation; whitelist exceptions. | README claims drastic scene-dependent FPS gains and says calculations run on spare threads. Release notes report lookup overhead under **1 ms every 5 ticks (~250 ms)** in one correctness-safe configuration (older comparison ~0.5 ms); that is not a universal cost. [README](https://github.com/tr7zw/EntityCulling/blob/main/README.md), [release notes](https://github.com/tr7zw/EntityCulling/releases). |
| **ImmediatelyFast** | Custom buffer implementation; collect immediate-mode entity/particle/text/HUD data and upload/batch fewer draws; atlas and framebuffer-switch reductions. | README’s controlled comparison is CPU-bottleneck dependent and does not justify one universal multiplier. The project explicitly warns GPU-bound scenes may not improve. [README](https://github.com/RaphiMC/ImmediatelyFast/blob/1.21.4/README.md), [source config](https://github.com/RaphiMC/ImmediatelyFast/blob/26.2/common/src/main/java/net/raphimc/immediatelyfast/feature/core/ImmediatelyFastConfig.java). |
| **ModernFix** | Cross-cutting bug fixes and allocation reduction; lazy/dynamic resource and renderer creation; dedup maps/registries; load-time optimisations. | README claims launch/world-load/memory improvements, but no single benchmark. A primary commit says lazy DFU saves “quite a bit of RAM”; per-commit claims must not be generalised. [README](https://github.com/embeddedt/ModernFix), [Lazy DFU commit](https://github.com/embeddedt/ModernFix/commit/c561d818f398f9b9f6b826db34b705a97c187f74). |
| **C2ME** | Parallel chunk generation, IO and loading; scheduler/backpressure; preserve vanilla parity by default. | README gives no fixed multiplier. A maintainer/user report estimates ~20% initial and ~40% 32-radius generation improvement (not controlled); another issue demonstrates C2ME can regress world-load time under some versions/configs. [README](https://github.com/RelativityMC/C2ME-fabric/), [maintainer discussion](https://github.com/RelativityMC/C2ME-fabric/issues/116), [regression report](https://github.com/RelativityMC/C2ME-fabric/issues/385). |
| **Nvidium** | GPU mesh shaders, bindless/sparse buffers, GPU-driven visibility/indirect terrain dispatch. | It is a backend for Sodium and requires NVIDIA/Turing-specific extensions; upstream makes no universal FPS promise. It is a model for optional mesh-shader path, not an AMD baseline. [README](https://github.com/MCRcortex/nvidium), [capability check](https://github.com/MCRcortex/nvidium/blob/dev/src/main/java/me/cortex/nvidium/Nvidium.java). |
| **Distant Horizons** | Persist/generate hierarchical distant terrain LODs; render simplified geometry beyond normal chunks; fade/transition where supported. | No universal upstream FPS number. Community reports vary from 40–60 FPS with shaders to 150–200 without in one setup; treat as anecdote and expect GPU cost from LODs. [benchmark project](https://github.com/Skillnoob/DH-Autobenchmark), [community report](https://github.com/Fabulously-Optimized/fabulously-optimized/issues/240). |
| **Bobby** | Cache server-sent chunks locally and render them outside server view distance; not a geometry simplifier. | Its gain is view-distance availability/less re-download, not intrinsic frame cost; it can increase storage and visible geometry. [README](https://github.com/Johni0702/bobby). |
| **Voxy** | Dedicated LOD world/renderer, compressed/columnar representation and GPU-oriented distant terrain. | Primary repo describes it as LOD renderer but does not give a general FPS number; secondary reports are highly hardware/config dependent. [repo](https://github.com/MCRcortex/voxy). |

### What maps and what does not

* **Directly transferable:** visibility cache + hysteresis; batching/indirect draws; immutable-data dedup; backpressure/IO queues; telemetry.
* **Transferable with redesign:** LODs, compact vertices, async mesh/build work, translucent sorting.
* **Not directly transferable:** Minecraft chunk graph/light engine and Java object/GC tricks. SA has sectors, IPL/IDE, RenderWare atomics/clumps, `CStreaming`, and timecycle state instead.

## 2. SA facts, limits and existing mods

### Renderer visibility

`gta-reversed` documents `tScanLists` (buildings, objects, vehicles, peds, dummies), `tRenderListEntry { CEntity*, distance }`, `CRenderer::ConstructRenderList`, `PreRender`, `ProcessLodRenderLists`, `SetupEntityVisibility`, `GetObjectsInFrustum`. plugin-sdk confirms 1.0 US defaults:

* invisible pointers: 150, base `0xB745D8`;
* visible super-LOD pointers: 50, base `0xB74830`, count `0xB76838`;
* visible LOD pointers: 1000, base `0xB748F8`, count `0xB76840`;
* visible entity pointers: 1000, base `0xB75898`, count `0xB76844`; invisible count `0xB7683C`;
* far clip `0xB76848`, LOD scale `0x8CD800`, low-LOD scale `0x8CD804`.

When caps overflow, entities can disappear/pop in. **Already solved / dependency:** Open Limit Adjuster and fastman92 Limit Adjuster can make renderer arrays/limits grow; use one configured adjuster, do not patch the same arrays again. Source: [plugin-sdk CRenderer](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CRenderer.cpp), [fastman92 RendererLimits](https://deepwiki.com/fastman92/fastman92_limit_adjuster/5.6-graphics-and-rendering-modules), [OLA config](https://github.com/ThirteenAG/III.VC.SA.LimitAdjuster/blob/master/doc/III.VC.SA.LimitAdjuster.ini).

Built-in helpers (verified 1.0 US docs/plugin-sdk): `CEntity::GetIsOnScreen` `0x534540`; `GetIsBoundingBoxOnScreen` `0x5345D0`; `IsVisible` `0x536BC0`; `CRenderer::SetupMapEntityVisibility` `0x553F60`. Use them as conservative broad-phase; `IsVisibleComplex`, occlusion details, and `ConstructRenderList` call-site patch addresses need binary/signature verification.

### Streaming and 32-bit constraints

`CStreaming::ms_channel` is `std::array<tStreamingChannel,2>` at `0x8E4A60`; each channel contains 16 model IDs/offsets and state/sector metadata. `LoadAllRequestedModels(bool)` is `0x40EA10`. `CStreaming::AddEntity` is `0x409650`, `RenderEntity` `0x4096D0`. The separate `CdStreamInfoSA` has 32 stream handles. Source: [Streaming.h](https://gta-reversed.github.io/gta-reversed/Streaming_8h_source.html), [Streaming.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Streaming.cpp), [CdStreamInfoSA](https://gta-reversed.github.io/gta-reversed/structCdStreamInfoSA.html).

The original engine counts resource sizes against a streaming-memory limit and unloads unreferenced/out-of-sight resources at pressure ([GTAMods Resource Streaming](https://gtamods.com/wiki/Resource_Streaming)). `MemoryAvailable`/streaming memory is already handled by OLA/fastman92 and Streaming Memory Fix variants. 32-bit pointer space remains the hard constraint: LAA can raise a 32-bit process’s usable address-space ceiling on 64-bit Windows, but fragmentation and RenderWare allocations still matter; do not assume a 2 GB/4 GB number is safe for every plugin. Keep large decoded Vulkan resources in the separate 64-bit renderer.

**Already solved / recommend instead of reimplementing:**

* **Open Limit Adjuster (OLA):** limit/streaming-memory/renderer-array adjustments; make it the single owner of limits.
* **fastman92 Limit Adjuster:** alternative broad limit adjuster with renderer and streaming configuration; do not load both for same field without checking logs.
* **SilentPatch:** fixes streaming deadlock, `FILE_FLAG_NO_BUFFERING` IMG read issue, streaming-memory ped-animation artifacts, and leaks; it is correctness/performance baseline, not an async renderer. [CHANGELOG](https://github.com/CookiePLMonster/SilentPatch/blob/dev/CHANGELOG-SA.md).
* **Streaming Memory Fix / `MemoryAvailable`:** raises/controls engine streaming budget; it does not eliminate 32-bit virtual address fragmentation or make resources deduplicated.
* **Improved Streaming:** gradual near-limit unload/preload policy and hole reduction; author says it avoids burst GC at hard limit. Depend on it or document incompatibility; do not duplicate its eviction hooks. [repo](https://github.com/SAMPTools/ImprovedStreaming), [author description](https://www.mixmods.com.br/2022/04/amanha-improved-streaming/).
* **Project2DFX:** distant draw/view distance, LOD coronas and optional distant cars; increasing range increases streaming/visibility load. Disable its `PreloadLODs` if using Improved Streaming as documented by its ecosystem, and treat Project2DFX distant geometry as input to our budget. [repo](https://github.com/thirteenag/iii.vc.sa.iv.project2dfx).

### Ped/vehicle, timecycle, procobj

`CPed::PreRender` is `0x5E8A20`; `CPed::ProcessControl` `0x5E8CD0`. `CEntity` exposes `PreRender`, `Render`, `UpdateAnim`; `CVehicle`/`CAutomobile` override `PreRender`, `Render`, `ProcessControl`, and collision paths, but this documentation set does not publish a verified common `CVehicle::PreRender` VA. Use per-class vtable/signature hooks (**UNVERIFIED**) rather than guessing one address. `CWorld::ProcessPedsAfterPreRender` is the post-render phase; do not skip it globally. Sources: [CPed](https://gta-reversed.github.io/gta-reversed/classCPed.html), [CEntity](https://gta-reversed.github.io/gta-reversed/Entity_8h_source.html), [CVehicle](https://gta-reversed.github.io/gta-reversed/classCVehicle.html), [CWorld](https://gta-reversed.github.io/gta-reversed/classCWorld.html).

Timecycle is global, not Minecraft block-light. `CTimeCycle::Update` computes current colour/sun/fog state; important static storage includes `m_CurrentColours` `0xB7C4A0`, boxes `0xB7C550`, `m_NumBoxes` `0xB7C480`, sun direction `0xB7CB14`; `CTimeCycleBox` is 0x28 bytes. Do not run it per entity or cache by entity incorrectly. A safe optimisation is once-per-frame instrumentation and renderer-side constant upload dedup; **not** changing gameplay lighting. [TimeCycle.h](https://gta-reversed.github.io/gta-reversed/TimeCycle_8h_source.html).

`ProcObjectMan_c` handles procedural plants/objects: global `g_procObjMan` `0xBB7CB0`, 128 `ProcSurfaceInfo` entries, 512 object pool entries, `Update`, `ProcessTriangleAdded/Removed`; constructor/destructor addresses are documented (`0x5A3E20`/`0x5A3090`), while source tables show `Init` around `0x5A3EA0`. Treat `Init/Update` exact hook address as **UNVERIFIED until pattern-checked**. Safe mapping is spatial dirty-region update/coalescing, not async mutation of RenderWare objects. [header](https://gta-reversed.github.io/gta-reversed/ProcObjectMan_8h_source.html).

## 2.1 Explicit mapping: Minecraft idea → concrete SA change

| Minecraft technique | SA analogue | Concrete change | Boundary / non-goal |
|---|---|---|---|
| Sodium chunk meshing | RenderWare-to-Vulkan extraction | Build/update immutable mesh packets when model/LOD/material changes; publish compact transform/material records to existing GPU-culling module. | Do not rebuild a Minecraft-like chunk graph in the game process; RenderWare object creation remains game-thread-safe path. |
| Sodium compact vertices | Renderer mesh/instance ABI | Quantise only where visual error is bounded; use packed normals/tangents/colour and 16/32-bit indices per mesh; keep a high-precision fallback. | Must preserve skinning, vehicle damage/remap, alpha and UV precision; measure image diffs. |
| Sodium multidraw/region batches | Vulkan indirect instancing | Sort by `(pass, model/material key, texture set, skinning)` and emit indirect draw commands; use the existing GPU-culling module. | Alpha/translucent draw order, mirrors and render-state changes are separate batches. |
| Sodium graph occlusion | SA sector/occluder graph or renderer depth pyramid | Build a read-only occluder proxy per sector/area; temporal visibility cache for ped/vehicle render setup. | Do not touch `CRenderer` pointer arrays or engine visibility flags; fail open on stale graph. |
| Sodium translucent sorting | SA alpha lists | Preserve existing alpha/underwater ordering; optionally sort renderer packet keys by conservative depth within a pass. | Never reorder particle, glass, corona, mirror or vehicle glass until capture tests pass. |
| Lithium collision/entity ticking | `CPed::ProcessControl`, `CVehicle::ProcessControl`, collision loops | First instrument and optimise allocations/duplicate queries; only skip client-only animation for far non-critical entities after the culling spec is validated. | `ProcessControl` is gameplay/AI/physics, not safe to early-return based on camera. |
| Starlight/ScalableLux light engine | `CTimeCycle::Update`, `CRenderer::SetupLightingForEntity`, renderer light constants | Run global timecycle once/frame; cache immutable current colour/sun/fog constants; deduplicate per-material/per-region light uploads. | SA does not have Minecraft block-light propagation. Do not change `CTimeCycle` semantics or per-entity light state. |
| FerriteCore dedup | 64-bit renderer texture/mesh cache | Intern identical decoded payloads with hash + byte equality, correct semantic/sampler key and fence-based lifetime. | Do not dedup mutable Rw textures, animated/damaged/remapped vehicle assets. Game-process pointers are not keys. |
| Entity Culling async raycast | ped/vehicle `PreRender` | Snapshot candidates on main thread; worker performs conservative frustum/occlusion; apply only at `CPed::PreRender` / validated vehicle vtable hook with hysteresis. | Render-only default; never remove world entities or suppress server/mission simulation. |
| ImmediatelyFast batching | RenderWare draw extraction / Vulkan submission | Gather entity/particle/UI packets in per-frame arenas, upload once and issue indirect batches; use renderer ImGui separately. | Avoid delayed lifetime bugs; flush before code requiring immediate readback and preserve UI ordering. |
| ModernFix lazy/dynamic resources | SA model/texture proxy lifetime | Defer renderer-side Vulkan allocation/upload until first use; release unused renderer resources by fence/LRU; avoid game-side lazy pointers. | Streaming/mission model references remain owned by SA; no `DeleteRwObject` from renderer. |
| C2ME parallel chunk gen/IO | `CStreaming` request/read/decode pipeline | Bounded read-ahead and priority queue around the existing two channels; worker only reads/decompresses into owned buffer; main thread commits. | No unbounded x86 allocations, no concurrent RenderWare mutation, no replacement of OLA/Improved Streaming eviction. |
| Nvidium mesh shaders | Vulkan `VK_EXT_mesh_shader` optional path | RTX 3060 path may use mesh/task shader or compute+indirect culling; RX 6600 uses standard Vulkan compute/indirect fallback. | Detect capabilities at runtime; shader path cannot be the only renderer. |
| Distant Horizons/Voxy LOD | SA buildings/terrain coarse LOD + far impostors | Generate renderer-owned hierarchical static LOD from loaded map/model packets; fade at controlled distance; integrate Project2DFX view/far-clip policy. | Do not promise interactive far entities; account for LOD GPU cost and transition. |
| Bobby cache | Persist renderer-owned static map packets | Optional disk cache of versioned static LOD/mesh packets keyed by asset/mod/config hash. | It is cache, not culling; invalidate on mod/model/timecycle/renderer ABI changes and never cache dynamic entities. |

**Lighting/animation cost caveat.** The consulted SA sources identify the relevant functions but do not publish a representative per-function CPU profile. It is therefore an assumption—not a measured fact—that `CPed::PreRender`/`UpdateAnim`, vehicle animation/component preparation, lighting setup and RenderWare submission are hot in a given scene. The telemetry plan must establish actual cost before optimisation; do not use Minecraft benchmark percentages as SA predictions.

## 3. New implementation specs ordered by impact/risk

### A. Entity culling (highest likely CPU gain, medium/high correctness risk)

Detailed implementation is in `ENTITY_CULLING_SPEC.md`. Default only suppresses render setup; never suppress game simulation. Use `CPed::PreRender` `0x5E8A20` as first verified hook. Vehicles require per-vtable `PreRender` hook (**UNVERIFIED**). `CEntity::UpdateAnim` and the caller that performs animation update are exported by name but their 1.0 US patch VA is **UNVERIFIED** in the consulted docs.

Expected gain: scene-dependent; near-zero in empty scenes, potentially large when many peds/vehicles are behind buildings. Do not import Minecraft percentages. Measure A/B CPU `PreRender`, animation, draw calls, p95/p99 frame time, and visibility errors. Async cache should use a bounded worker and immutable snapshots; temporal hysteresis (2 visible confirmations / 3–5 hidden samples) avoids flicker.

### B. Renderer batching/instancing (high impact, medium risk)

Use existing GPU-culling module. Game process publishes a compact per-instance record: model/material key, transform, tint, lighting key, flags, distance and entity ID; renderer process owns Vulkan buffers. Group by immutable `(model, material, pass, texture-set, skinning mode)`; use persistent mapped staging, indirect draw/count, and instance transforms. Keep alpha/translucent and vehicle damage/remap paths separate until depth/order rules are proven. Do not make RenderWare pointers cross-process.

Expected gain: CPU submission/driver overhead reduction; GPU gain only when overdraw/vertex workload permits. Measure draw/indirect count, descriptor updates, upload bytes, GPU timestamps and CPU submission time. Fallback must retain existing individual path.

### C. Async streaming IO (medium impact, high 32-bit risk)

Do not replace `CdStream` or add unbounded threads. Hook/observe `CStreaming::LoadAllRequestedModels` `0x40EA10` and request enqueue (function VA **UNVERIFIED**); retain the two engine channels and 32 handle model. Implement a bounded priority queue only for disk reads, with cancellation/version token; decode/CreateRwObject and all game memory mutation remain game-thread/main-thread unless proven thread-safe. Never call RenderWare creation from worker. Respect OLA/Improved Streaming ownership of budgets.

Expected gain: lower blocking/stutter and request latency, not necessarily average FPS. Measure queue wait, disk read, `ProcessLoadingChannel`, model decode, main-thread commit, channel idle ratio, dropped/cancelled requests and address-space high-water mark. Disable if p99 commit exceeds baseline or crashes/holes increase.

### D. 64-bit renderer memory dedup (medium memory gain, low game-process risk; renderer correctness risk)

At renderer IPC ingest, hash canonical immutable payloads: decoded texture bytes plus format/mips/colour space, and model/mesh streams plus index format/material/skeleton layout. Intern by `(content hash, semantic key)`; retain independent logical handles and refcounts. Never merge animated textures, mutable dynamic lights, vehicle paint/remap, damaged mesh variants, skinned per-instance buffers, or resources with differing sampler/colour-space semantics. Collision-resistant hash must be followed by byte/metadata equality. Evict only when no game-frame fence references resource.

Expected gain: VRAM/system memory proportional to duplicate payloads; no direct game-process address-space gain. Measure unique vs canonical bytes, dedup hit rate, upload bytes, GPU memory, evictions, frame spikes and visual hash/capture diffs. Keep a kill switch.

### E. Frame pacing and telemetry (low risk, required)

Game process: QPC/`QueryPerformanceCounter` scopes around `CWorld`/ped/vehicle ProcessControl, `ConstructRenderList`, CRenderer PreRender, `CStreaming` request/load/commit, procobj, timecycle, IPC submit. Use per-frame ring buffer, no allocation/logging on hot path. Renderer: Vulkan timestamp queries around acquire, upload, cull, opaque, alpha, post, UI, present; expose calibrated CPU/GPU relation if available. Overlay via existing renderer ImGui: frame ms p50/p95/p99, CPU systems, GPU passes, visible/cull candidates, draw/indirect count, streaming queue and memory, dropped IPC frames.

**1080p target budget, ~13 ms GPU (starting budget, not measured):**

| Component | Budget | Budget rule |
|---|---:|---|
| game simulation (ped/vehicle/world) | 2.5 ms | p95 <= 3.5 ms; never skip unsafe simulation |
| game visibility + PreRender | 1.2 ms | p95 <= 1.8 ms after culling |
| streaming/IPC CPU work | 0.8 ms | p95 <= 1.2 ms; IO wait separate |
| renderer upload + GPU culling | 1.0 ms | no per-frame allocation; indirect count stable |
| renderer opaque/alpha/world | 9.0 ms | leaves ~4 ms of 13 ms for UI/post/variance only if actual pass is below 13 |
| UI/post/present overhead | 1.0 ms | measured separately; total GPU must remain <=13 ms |
| **GPU frame total** | **13.0 ms** | p95 <=13.0, p99 reported; avoid average-only claims |

The rows are accounting targets, not additive performance promises: for GPU use 13 ms as the hard total and report overlap/async queues. Test identical camera routes: downtown dense peds, interior/occluder, traffic, Project2DFX horizon, procobj vegetation, streaming fly-through. Test RTX 3060 and RX 6600, 1080p, fixed driver/game build, vsync off and then frame cap. Report baseline, each feature alone, combined, and disabled fallbacks.

## 4. Acceptance and rollback gates

* Build against exact 1.0 US and verify PE timestamp/hash; every hook has prologue/signature check and fails closed.
* Render-only culling first. Gameplay/tick culling is opt-in and must be disabled during missions, cutscenes, replay, interiors with scripted actors and network/client authoritative modes.
* Capture 30-minute stress runs; no crash, deadlock, missing collision, mission failure, animation corruption, streaming holes, or persistent pop-in.
* A/B comparisons require same save, weather/time, camera path, traffic seed where possible. Use p50/p95/p99 CPU/GPU frame times, not FPS average.
* Any existing mod that owns a hook/limit is a dependency/conflict: OLA vs fastman92; Improved Streaming vs custom streaming eviction; Project2DFX view/preload settings; SilentPatch baseline.

## Sources

### Minecraft primary
* [Sodium](https://github.com/CaffeineMC/sodium/) and [DefaultChunkRenderer](https://github.com/CaffeineMC/sodium/blob/ed6c1afe/common/src/main/java/net/caffeinemc/sodium/client/render/chunk/DefaultChunkRenderer.java)
* [Lithium](https://github.com/CaffeineMC/lithium/) and [configuration wiki](https://github.com/CaffeineMC/lithium/wiki/Configuration-File/de4c34c9b0fbb442d7b13952d3353fa176716763)
* [Starlight](https://github.com/PaperMC/Starlight/), [ScalableLux](https://github.com/RelativityMC/ScalableLux), [technical details](https://github.com/RelativityMC/ScalableLux/blob/ver/26.1.0/TECHNICAL_DETAILS.md)
* [FerriteCore](https://github.com/malte0811/FerriteCore), [memory summary](https://github.com/malte0811/FerriteCore/blob/main/summary.md)
* [Entity Culling](https://github.com/tr7zw/EntityCulling/blob/main/README.md), [release notes](https://github.com/tr7zw/EntityCulling/releases)
* [ImmediatelyFast](https://github.com/RaphiMC/ImmediatelyFast/blob/1.21.4/README.md)
* [ModernFix](https://github.com/embeddedt/ModernFix), [Lazy DFU commit](https://github.com/embeddedt/ModernFix/commit/c561d818f398f9b9f6b826db34b705a97c187f74)
* [C2ME](https://github.com/RelativityMC/C2ME-fabric/), [client/generation discussion](https://github.com/RelativityMC/C2ME-fabric/issues/116)
* [Nvidium](https://github.com/MCRcortex/nvidium/), [capability source](https://github.com/MCRcortex/nvidium/blob/dev/src/main/java/me/cortex/nvidium/Nvidium.java)
* [Distant Horizons benchmark tooling](https://github.com/Skillnoob/DH-Autobenchmark), [Voxy](https://github.com/MCRcortex/voxy), [Bobby](https://github.com/Johni0702/bobby)

### GTA SA primary / community reverse engineering
* [gta-reversed CRenderer](https://gta-reversed.github.io/gta-reversed/classCRenderer.html), [Renderer.h](https://gta-reversed.github.io/gta-reversed/Renderer_8h_source.html), [plugin-sdk CRenderer](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CRenderer.cpp)
* [gta-reversed CEntity](https://gta-reversed.github.io/gta-reversed/classCEntity.html), [Entity.h](https://gta-reversed.github.io/gta-reversed/Entity_8h_source.html), [CEntity plugin-sdk addresses](https://ishlun.github.io/d0/dcd/plugin__sa_2game__sa_2_c_entity_8cpp_source.html)
* [CPed](https://gta-reversed.github.io/gta-reversed/classCPed.html), [CVehicle](https://gta-reversed.github.io/gta-reversed/classCVehicle.html), [CWorld](https://gta-reversed.github.io/gta-reversed/classCWorld.html)
* [CStreaming.h](https://gta-reversed.github.io/gta-reversed/Streaming_8h_source.html), [CStreaming.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Streaming.cpp), [CdStreamInfoSA](https://gta-reversed.github.io/gta-reversed/structCdStreamInfoSA.html)
* [GTAMods Resource Streaming](https://gtamods.com/wiki/Resource_Streaming), [SA Limit Adjuster](https://gtamods.com/wiki/SA_Limit_Adjuster)
* [Open Limit Adjuster](https://github.com/ThirteenAG/III.VC.SA.LimitAdjuster), [fastman92 renderer limits](https://deepwiki.com/fastman92/fastman92_limit_adjuster/5.6-graphics-and-rendering-modules)
* [SilentPatch source/changelog](https://github.com/CookiePLMonster/SilentPatch/blob/dev/CHANGELOG-SA.md), [Improved Streaming](https://github.com/SAMPTools/ImprovedStreaming), [Project2DFX](https://github.com/thirteenag/iii.vc.sa.iv.project2dfx)
* [CTimeCycle](https://gta-reversed.github.io/gta-reversed/TimeCycle_8h_source.html), [ProcObjectMan](https://gta-reversed.github.io/gta-reversed/ProcObjectMan_8h_source.html)

