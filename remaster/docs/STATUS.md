# Статус и проверяемость

Этот файл разделяет **проверено исходниками/тестами** и **ещё не доказано в
игре**. `built+tested` означает, что заявленные локальные тесты/скрипты модуля
прошли или предусмотрены README; это не означает in-game release.

| Область | Что подтверждено | Что осталось |
|---|---|---|
| Upstream renderer | README описывает 32-bit hook → shared-memory queue → 64-bit Vulkan process; build needs CMake/Vcpkg/compiler and Ultimate ASI Loader | upstream сам называет backend incomplete/buggy; полный remaster merge и target release не доказаны |
| `ik` | Header-only C++17; ~600k checks, sanitizers/C++20/О0 и mutation review описаны; Linux CI script | MSVC первый прогон оставлен CI; SA adapter/in-game не проводились |
| `mm` | 27D features, exact accelerated/brute equivalence на 32k random queries и tests; SMMDB reader reviewed | MSVC CI; реальные SA pose extraction, production retarget/rest pose, populated legal mocap DB и in-game |
| `anim-asi` | Один guarded `0x532B20` hook, vanilla-first/MM/IK/reaction order, fixed 256-slot caches, pure-IK fallback, source-verified 1.0 US ABI | чистый exe, clump, production SMMDB и loader отсутствовали; first-frame matrices, trampoline cache behavior, collision and skin output/in-game не проверены; MSVC CI |
| `entity-culling` | Hook signature/PE guard, conservative safety list, hysteresis/fail-open and portable culling tests; current patch map says disjoint range | `process_line_of_sight` callback null; occlusion queue not wired; MSVC and in-game false-negative/stress validation |
| `ragdoll` | 13-part model, joint/backend contracts, COL conversion, Jolt API review, portable tests PASS | Jolt checkout/x86 compile, exact COL2/private HAnim offsets, SA world adapter, MSVC and in-game physics/write-back |
| `gpucull` | C++/GLSL shared math, CPU reference, HZB odd-size handling, two-phase reject and indirect metadata | Vulkan SDK/driver/SPIR-V and renderer descriptor integration/GPU image tests |
| `atmosphere` | C++ sanitizer tests and GLSL lexical smoke; resource/shader integration plan documents correct RT owner/order | no `glslangValidator` means lexical pass ≠ SPIR-V; module not integrated into renderer; LUT/cloud GPU and in-game art validation |
| `gi` / DDGI | DDGI CPU tests and source-level pass/barrier/fallback design; integration notes list descriptor/resource flow | exact RT renderer source was absent for one drop; no Vulkan SDK/glslang; MSVC, descriptor/TLAS/scroll/energy GPU and in-game validation |
| Raster lighting | math/test source, CSM + clustered pass and exact integration anchors/bindings | must merge hunks into renderer; shader compiler include root, depth views, MSVC/Vulkan validation and in-game scenes remain |
| TAA | C++ tests, history/jitter/disocclusion algorithm and integration order described; Engine `TAAEnabled` default true | `glslangValidator` absent; `RTPrimaryRaysPass.cpp.hunk` must be applied; storage-image barriers/Vulkan validation; raster has no TAA velocity attachment |
| Texture streaming | DDS header/mip validation, thread-safe residency manager and unit tests; IO returns bytes while main thread owns Vulkan | no upstream residency/descriptor/fence adapter; immediate `RasterData::Release` is unsafe without adapter; no renderer/GPU test |
| Telemetry | SPSC fixed ring, named timers, CSV windows, source-derived cooperative `0x53E981` call-site guard; saperf computes p50/p95/p99/lows/stutters | ASI MSVC/in-game capture; GPU timestamps are explicitly not implemented/verified |
| `sahlod` | INST/IDE/IPL facts and own HLOD writer/tests; HD rows point to new HLOD, old rows retained | binary IPL not rewritten; arbitrary multi-level chains intentionally unsupported; loader/mod-loader and in-game streaming/art checks |
| Offline tools | READMEs document tests, deterministic formats, read-only `--game`/separate `--out`, stage reports | actual user game copy, production art, encoder quality and legal attribution still need review |
| `remix` | prototype requirements/risks and capture categories documented | not default renderer path; RTX/Runtime/asset capture/material/skin/water validation not complete |

## Адреса и границы

Patch map documents disjoint staged ranges: `remaster_anim.asi`
`0x00532B20–0x00532B26`, telemetry cooperative call `0x0053E981–0x0053E986`,
entity culling `0x005E8A20–0x005E8A27`. This is source evidence for the chosen
1.0 US addresses, not a substitute for a live executable test. The map also
states that culling currently calls no fixed game function and that telemetry
chains the live rel32 target rather than substituting a hard-coded target.

## Required gates before a player-facing “stable” release

1. MSVC Win32/x64 CI for all ASI/renderer merge targets, with warnings/errors and
   CTest results saved.
2. `glslangValidator -V --target-env vulkan1.2` for every shader entry point,
   then Vulkan validation layers on representative GPU drivers.
3. Real GTA SA 1.0 US smoke/stress tests: save load, mission, interior,
   cutscene, streaming fly-through, peds/vehicles, weather, ragdoll and clean
   uninstall; compare capture with feature toggles.
4. A/B telemetry uses same save/camera/weather and reports p50/p95/p99, not only
   average FPS. No fixed FPS multiplier is supported by the consulted sources.
5. Art/legal gate for PBR, seams, HLOD and motion data; no Rockstar files in
   release and no LaFAN1/Mixamo data.

## Evidence map

- Module implementation evidence: each module's `README.md`, `REVIEW.md`,
  `INTEGRATION.md` and tests.
- Patch ownership: `docs/PATCH_MAP.md`.
- Renderer constraints:
  [gtaRenderHook remaster README](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/README.md).
