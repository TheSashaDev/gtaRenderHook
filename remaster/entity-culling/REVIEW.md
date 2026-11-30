# Hostile code review — entity culling

## Verdict

**CONDITIONALLY ACCEPTABLE FOR SOURCE-REVIEWED TESTING; NOT game-release verified.** The fixed decision core is conservative and the portable tests pass. It must remain disabled until the exact 1.0 US executable is inspected in-process and the hook is exercised in-game.

## Findings by severity

### Critical — original hook ran under loader lock

Original `DllMain` called `TryInstall`, which can parse PE structures, allocate executable memory, change page protection, and install a detour while Windows holds the loader lock. This is a loader-lock deadlock/crash risk. Fixed: `DllMain` now records the module handle and disables thread callbacks only; `InitializeASI` performs the idempotent installation path.

Evidence: Microsoft loader-lock guidance is external to this repository; the fixed code documents the invariant in `src/dllmain.cpp`. The hook mechanics use `VirtualAlloc`, `VirtualProtect`, and `FlushInstructionCache` in `src/hooking.hpp`.

### High — skipping `PreRender` skipped gameplay-visible render-side effects

The original safety list did not account for all side effects in gta-reversed `CPed::PreRenderAfterTest`: `UpdateRpHAnim`, shadow submission, minigun/weapon transforms, rain splash/blood/wetness effects, wind/earthquake animation edits, player shoulder-bone work, and state later consumed by bone queries/aiming. Fixed: weapon, gunflash, and goggles pointers force visible; unknown state remains fail-open; shadow candidates receive a separate 15 m visible margin.

Evidence: [gta-reversed Ped.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Ped/Ped.cpp), especially `PreRenderAfterTest`; [plugin-sdk CPed.h](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CPed.h) for fields and verified CPed offsets.

### High — ped shadows can remain visible outside the ped frustum sphere

The original culler could reject a ped based only on its frustum sphere. `PreRenderAfterTest` can enqueue dummy or realtime shadows, and the game uses `MAX_DISTANCE_PED_SHADOWS = 15.0f`. Fixed: snapshots mark shadow candidates and the core fails visible within a 15 m camera-distance margin.

Evidence: [gta-reversed Shadows.h](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Shadows.h), [gta-reversed Ped.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Ped/Ped.cpp).

### High — loader/version check was weaker than the absolute-VA contract

The original checked PE32, I386, image base, size, and the Hoodlum marker but did not explicitly require the module to be mapped at `0x00400000`. Fixed: `IsSa10UsModule` rejects any other module base before using the absolute VAs. The marker remains `*(uint32_t*)(base+0x1000) == 0x16197BE9`.

Evidence: version guard is implemented in `src/hooking.hpp`; absolute camera/entity addresses are corroborated by [plugin-sdk CCamera.cpp](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CCamera.cpp) and [gta-reversed Camera.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Camera.cpp).

### Medium — radius provenance was overstated

The original used `2.0F` without saying whether it was an engine field. Fixed and documented: 2.0 m is a **policy bound**, not an engine-read radius. It is conservative for a roughly 1.8 m ped around the matrix position, animated limbs, and held weapons. It is supplemented—not replaced—by the 15 m shadow margin.

Evidence: `PROVENANCE.md`; [gta-reversed CPed.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Ped/Ped.cpp) demonstrates weapon/bone/shadow effects but does not provide a universal ped sphere field used here.

### Medium — camera plane sign convention needed explicit proof

Fixed documentation records the actual convention: gta-reversed computes `offset = normal.Dot(GetPosition())`, and `IsSphereVisible` rejects when `point.Dot(normal) > radius`; the adapter’s stored plane test is equivalent to `point.Dot(normal) <= offset + radius`.

Evidence: [gta-reversed Camera.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Camera.cpp), [plugin-sdk CCamera.h](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CCamera.h).

### Medium — 32-bit pointer assumptions were not made visible to host tests

The fixed adapter retains 32-bit `uint32_t` pointer reads and adds Win32-only assertions. Tests mutate adjacent fields to ensure a hypothetical host-sized read would overlap the next field.

### Low — MSVC macro hazards

The fixed source uses `(std::min)` / `(std::max)` and avoids banned short identifiers in the source implementation. Portable tests pass with strict warnings.

## What remains unverifiable without the game

* No in-game launch was possible. Therefore trampoline execution, exact bytes at `0x5E8A20`, the seven-byte prologue, the return at `0x5E8A27`, runtime page permissions, and interaction with other ASIs remain unverified.
* Public source proves the VMT address `CPed::PreRender = 0x5E8A20` ([Ped.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Ped/Ped.cpp)); it does not, by itself, prove the requested raw executable byte sequence. The runtime expected-byte check is therefore essential.
* The adapter’s many conservative bit predicates and physical flags should be byte-checked against a live 1.0 US object before enabling culling. Unknown reads are guarded by the hook’s SEH boundary, but SEH is not a semantic validation of an offset.
* No live proof exists here that all downstream gameplay systems have already consumed or no longer need every bone/weapon/particle side effect after `PreRender`.
