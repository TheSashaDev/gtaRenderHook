# lodfix conflict audit — `0x00553770–0x00553775`

Audit target: GTA San Andreas 1.0 US `CRenderer::ProcessLodRenderLists` at
`0x00553770`, and any caller/call-site patch that could replace the same
behavior. The audit searched the requested source trees for `ProcessLodRenderLists`,
`LodRender`, `0x553770`, the LOD list globals, rendered-child counters, and
LOD-parent/super-low-LOD logic. The relevant entrypoint/LOD files were read
directly. GitHub indexed-search rate limiting prevented claiming an exhaustive
full-repository sweep for every vendor, so absence claims below mean no match in
the reviewed files plus the targeted exact-term searches. Within that scope, no
requested source contains a direct patch or hook at
`0x00553770–0x00553775`, and no requested source contains a direct
`ProcessLodRenderLists` call-site patch.

| Source | Direct byte/hook result | Vanilla-partial-LOD interaction | Evidence |
|---|---|---|---|
| **SilentPatch SA** | No direct match for `0x553770`/`ProcessLodRenderLists` in the reviewed `SilentPatchSA` source. Its visible SA code is broad versioned binding and compatibility infrastructure, not an owner of this address. | No explicit use of `m_NumLodChildrenRendered` or `m_bDisplayedSuperLowLOD` found in the reviewed source. | [`SilentPatchSA.cpp:30-95`](https://github.com/CookiePLMonster/SilentPatch/blob/74976544adc196fa664831ddc59778e684cf6af0/SilentPatchSA/SilentPatchSA.cpp#L30-L95) |
| **Project2DFX / SALodLights** | No direct `0x553770` or `ProcessLodRenderLists` patch. Explicit hooks include `0x53DFE2`, `0x6FC7A0`, `0x5B3F4C`, `0x5B3D9F`, and pattern hooks. | **Semantic interaction only:** optional `bPreloadLODs` captures linked LODs, requests their models, loads them, and creates their RW objects; this reduces independent-streaming partial states but does not rely on or replace vanilla parent-selection logic. Its ObjectDistance hooks alter range/alpha and IPL requests, not child counters. | [`SALodLights/dllmain.cpp:90-220`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/dllmain.cpp#L90-L220), [`ObjectDistance.hpp:80-160`](https://github.com/ThirteenAG/III.VC.SA.IV.Project2DFX/blob/0d16c6bb155f4a5fee55f9e82d03c9f343db2324/source/SALodLights/ObjectDistance.hpp#L80-L160) |
| **SkyGfx** | No direct `0x553770`/`ProcessLodRenderLists` hook. It patches nearby RenderEverythingBarRoads camera/render calls at `0x553C78`, `0x553C9A`, `0x553CD1`, and `0x553CEC`; the explicit `0x553CB8` LOD-render patch is commented out. | **Semantic interaction only:** SkyGfx changes the later renderer hot path and render-state/pipeline behavior. It does not alter child counters or the LOD list. | [`src/main.cpp:720-830`](https://github.com/aap/skygfx/blob/926616a3f31deaf0d300b3752383314db28994f0/src/main.cpp#L720-L830), [`src/gta.cpp:1-20`](https://github.com/aap/skygfx/blob/926616a3f31deaf0d300b3752383314db28994f0/src/gta.cpp#L1-L20) |
| **modloader** | No direct LOD renderer patch. Its fixed hooks are WinMain `0x8246EC`, Idle `0x53ECBD`, and FrontendIdle `0x53ECCB`. | No LOD-state logic; only per-frame loader work. | [`src/core/loader.cpp:38-83`](https://github.com/thelink2012/modloader/blob/c44a5bdbf2e56223ca0023f25d4d2d1d996ec9b5/src/core/loader.cpp#L38-L83) |
| **CLEO 5** | No `0x553770` patch. CLEO owns the separate `MA_CALL_GAME_PROCESS` call site `0x0053E981` on US10/EU10. | No LOD-state logic in the reviewed version table. | [`CGameVersionManager.cpp:7-16`](https://github.com/cleolibrary/CLEO5/blob/3a31a8d6c598019d31c6bf661e5f05e0d68c0559/source/CGameVersionManager.cpp#L7-L16) |
| **Widescreen Fix** | No direct `0x553770` patch or fixed LOD call-site patch. It installs pattern-based WinMain, main-loop, reset, and EndScene observers. | Main-loop observer only; no LOD counters or parent-selection logic. | [`dllmain.cpp:10-52`](https://github.com/ThirteenAG/WidescreenFixesPack/blob/master/source/GTASA.WidescreenFix/dllmain.cpp#L10-L52) |
| **gtaRenderHook / remaster** | No direct `0x553770` patch or `ProcessLodRenderLists` hook. It patches nearby renderer calls at `0x553C78`, `0x553C9A`, `0x553CD1`, `0x553CEC`, plus static-shadow sites. | **Semantic interaction only:** it replaces selected renderer/RW callbacks and suppresses parts of the LOD rendering hot path, but does not modify the LOD list counters. | [`gta_sa_render_hook/dllmain.cpp:190-280`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/dllmain.cpp#L190-L280), [`idle_hook.cpp:20-118`](https://github.com/TheSashaDev/gtaRenderHook/blob/694259a566479e73d4038ec677eb5c8a13a9c345/gta_sa_render_hook/idle_hook.cpp#L20-L118) |

## Decision

There is no direct conflict at `0x00553770–0x00553775`, so no cooperative E8
migration was required. The existing fail-closed prologue detour remains the
least speculative strategy: gta-reversed verifies the function address and
shows `ConstructRenderList()` calling `ProcessLodRenderLists()`, but the pinned
C++ source does not publish the caller's machine-code bytes. We therefore do
not invent an E8 call-site signature. The ASI continues to verify the exact
function prologue `51 53 55 56 57` and the Hoodlum image marker before writing.

The nearest caller-level hook conflict is CLEO's separate `0x0053E981` game-process
call site, which belongs to telemetry and is already handled by its cooperative
live-target chaining design; it does not overlap lodfix's renderer-function
range.
