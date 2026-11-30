# Hostile review: unified GTA SA animation ASI

## Verdict

The supplied MM ASI was **not safe to ship**. It had a second hook conflict with
the reviewed IK ASI, no IK execution in the MM path, an incorrect assumption
that local-space hierarchies should simply be rejected without an explicit
space contract, unchecked `nodeInfo`, and a heap-allocating per-ped
`unordered_map` cache. The fixed module has one guarded hook, pure-IK fallback,
fixed cache storage, and explicit world/LTM math. It remains a source-verified
adapter, not an in-game proof.

## Critical: matrix space

* [`CClumpModelInfo::CreateInstance`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Models/ClumpModelInfo.cpp)
  and [`SetClump`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Models/ClumpModelInfo.cpp)
  assign `rpHANIMHIERARCHYUPDATEMODELLINGMATRICES | rpHANIMHIERARCHYUPDATELTMS`.
  The source does not set `rpHANIMHIERARCHYLOCALSPACEMATRICES`.
* The plugin-sdk header defines `LOCALSPACEMATRICES = 0x4000` and documents it
  as “calculates matrices in a space relative to its root”: [rphanim.h](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/rw/rphanim.h).
* librw's `HAnimHierarchy::updateMatrices` initializes `rootMat` from the
  parent frame LTM unless `LOCALSPACEMATRICES` is set: [hanim.cpp](https://github.com/aap/librw/blob/master/src/hanim.cpp).

**Conclusion:** SA ped palettes in this path are world/LTM, not root-relative
local matrices. World collision hits and the palette are therefore already in
the same coordinate space. The old code's rejection is retained as a safety
fence but now the contract is explicit and all pose/IK operations use world
matrices. If a non-SA hierarchy ever has 0x4000, the module refuses it; it does
not cast world hits as local or write them back. `pose_space.hpp` proves the
inverse/compose operation required if a future adapter supplies a root LTM.

## Critical: double hook

Both supplied ASIs target `0x532B20` with prologue `56 8B F1 8B 46 18` and a
trampoline return at `0x532B26`. The fix has exactly one hook and calls vanilla
first, then MM (PLAYER only), IK (all eligible peds), reaction slot, and one
write-back. A named process mutex plus exact prologue check refuses a second
copy or a changed executable. README explicitly prohibits installing the
standalone IK ASI with this one.

## High: ABI/address review

The following claims are source-backed; these addresses are not used as
unnecessary hooks in the runtime. They are all VA for image base `0x00400000`
and are valid only after the marker check.

| VA | ABI and source evidence |
|---|---|
| `0x532B20` | `CEntity::UpdateRpHAnim`, member method (`__thiscall`); [Entity.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Entity.cpp) hook registration and body. |
| `0x7C5120` | `RwMatrix* __cdecl RpHAnimHierarchyGetMatrixArray`; [rphanim.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/RenderWare/rw/rphanim.cpp). |
| `0x7C51A0` | `RwInt32 __cdecl RpHAnimIDGetIndex`; same source. |
| `0x7C51D0` | `RwBool __cdecl RpHAnimHierarchyUpdateMatrices`; same source and vanilla `UpdateRpHAnim`. |
| `0x734A40` | `RpHAnimHierarchy* __cdecl GetAnimHierarchyFromSkinClump`; [plugin-sdk common.cpp](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/common.cpp). |
| `0x5E0170` | `bool __thiscall CPed::IsAlive`; [Ped.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Ped/Ped.cpp). |
| `0x5E3960` | `bool __thiscall CPed::IsPedInControl`; same source. |
| `0x5DF8F0` | `bool __thiscall CPed::IsPlayer`; same source. |
| `0x5E4A00` | virtual `void __thiscall CPed::SetMoveAnim`; same source's VMT install and definition. |
| `0x5DEC10` | `void __thiscall CPed::SetMoveAnimSpeed(CAnimBlendAssociation*)`; same source. |
| `0x688810` | `bool __thiscall CTaskSimplePlayerOnFoot::ProcessPed(CPed*)`; [TaskSimplePlayerOnFoot.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Tasks/TaskTypes/TaskSimplePlayerOnFoot.cpp). |
| `0x6883D0` | `int32 __thiscall CTaskSimplePlayerOnFoot::PlayerControlZelda(CPlayerPed*, bool)`; declaration confirms it is a non-static member: [header](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Tasks/TaskTypes/TaskSimplePlayerOnFoot.h). |
| `0x4D3AA0` | `cdecl CAnimManager::AddAnimation(RpClump*, int, int)`; [plugin-sdk CAnimManager.cpp](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CAnimManager.cpp). |
| `0x4D4410` | `cdecl CAnimManager::BlendAnimation(RpClump*, CAnimBlendHierarchy*, int, float)`; same source. |
| `0x4D4610` | `cdecl CAnimManager::BlendAnimation(RpClump*, int, int, float)`; same source. |

The requested CPed layout is directly validated by plugin-sdk
[`CPed.h`](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CPed.h):
`m_vecAnimMovingShiftLocal +0x4D8`, `m_vecAnimMovingShift +0x550`, and current
heading `+0x558`. Runtime only reads the latter two for MM intent and never
writes movement state.

The fixed runtime uses only calls it actually needs (`0x532B20`, `0x7C5120`,
`0x7C51A0`, `0x734A40`, `0x5674E0`, `0x5E0170`, `0x5E3960`, `0x5DF8F0`, camera
position, timer). Unused addresses are deliberately not installed or called.

## High: ray ABI and safety

`CWorld::ProcessVerticalLine` is `cdecl` at `0x5674E0`; its source constructs
`CColLine{origin, {origin.x, origin.y, distance}}`, so the second argument is
an endpoint Z, not a length: [World.cpp](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/World.cpp).
The unified call subtracts `ray_length` from the world origin Z. The hook has a
C++ exception boundary plus an SEH leaf for access violations; any exception
sets a permanent disabled flag. All matrix/node counts and pointers are
checked before use.

## Medium: math and continuity

* `relative(parent, child)` is `inverse(parent) * child` using RW columns.
* RW and samm both use `(x,y,z,w)` quaternions; `FromColumns` and `ToColumns`
  use `(right,up,at)`. Conjugation is used only as inverse of a normalized
  rotation.
* Root translation/root rotation from SMMDB are stripped. Vanilla movement owns
  CPed translation and inertializer transitions preserve pose continuity.
* Published `saik` sanitizers and controller finite checks guard NaN/Inf.
* Database/controller vectors reserve/resize during configure; IK cache is a
  fixed 256-entry array, so the animation hook performs no map allocation.

## Medium: loader and build

`DllMain` does only `DisableThreadLibraryCalls`. Initialization is idempotent
through `InterlockedCompareExchange`; the exported initializer does PE checks,
mutex acquisition, and code patching outside the loader callback. Source-level
checks prove the marker and prologue; no game process was available here.

## Known limits that remain honest

1. No clean GTA executable, RenderWare clump, or populated production SMMDB was
   available to execute. We cannot prove first-frame visual correctness,
   trampoline instruction-cache behavior under a real loader, actual pointer
   validity, ray collision selection, or skin-render output without the game.
2. Reactions are intentionally a clean callback slot only; they are not guessed
   from CPed offsets.
3. The source proves the SA model creation flags; a mod that mutates hierarchy
   flags at runtime is refused if it enables local matrices rather than being
   guessed at.
