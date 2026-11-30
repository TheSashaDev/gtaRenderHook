# lodfix — multi-child LOD visibility ASI

`remaster_lodfix.asi` targets only the classic 32-bit GTA San Andreas 1.0 US
Hoodlum executable. It fixes the renderer transition where one streamed HD
child can hide a multi-child LOD parent while another child is still absent.
That is the source of map/HLOD holes during independent streaming.

## Behavior

The ASI runs a small, allocation-free adapter immediately before the original
`CRenderer::ProcessLodRenderLists` function. For each LOD-list entry, a child
whose parent has `0 < renderedChildren < totalChildren` is removed from that
frame's LOD list. The partial parent counter is then changed to zero and the
original game function is called. Vanilla therefore takes its existing
fallback path and renders the parent. This intentionally selects one
representation: partially rendered children are suppressed to avoid both a
hole and parent/child z-fighting. Groups with no rendered children, all
rendered children, or one child are untouched.

The game increments the parent's rendered-child counter only when the HD
model alpha is 255 (`Renderer.cpp`, the `m_nAlpha == 255` branch), so a
translucent child is correctly treated as not fully rendered. The adapter is
O(n), uses two bounded passes over the existing list, and performs no heap
allocation.

## Verified SA 1.0 US facts

* `CRenderer::ProcessLodRenderLists` is **0x00553770**, as registered by
  `RH_ScopedInstall(ProcessLodRenderLists, 0x553770)` in the pinned
  [`Renderer.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.cpp#L16-L48).
* The list entry is `{ CEntity* entity; float distance; }` and the list end
  global is `CRenderer::ms_pLodRenderList` at **0x00B745D0**. The renderer
  header also identifies `ms_pLodDontRenderList` at `0x00B745CC`, visible LOD
  array `0x00B748F8`, and visible-LOD count `0x00B76840` in
  [`Renderer.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.h#L49-L95).
* `GetLodRenderListBase()` returns `PC_Scratch + 24`; pinned `common.h`
  defines `PC_Scratch` as **0x00C8E0C8**, making the LOD-list base
  **0x00C8E0E0**. The scratch declaration is visible in the public
  [`common.h`](https://gta-reversed.github.io/gta-reversed/common_8h_source.html#l72),
  and the base calculation is in
  [`Renderer.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.cpp#L134-L149).
* The explicit SA 1.0 US CEntity offsets are independently listed by
  plugin-sdk: `m_pRwObject=0x18`, flags at the bitfield following that pointer
  (`0x1C`), `m_pLod=0x30`, `m_nNumLodChildren=0x34`,
  `m_nNumLodChildrenRendered=0x35`, and `sizeof(CEntity)=0x38` in
  [`plugin-sdk CEntity.h`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CEntity.h#L124-L151).
  With the preceding `m_pRwObject` at `0x18`, the four-byte `m_nFlags`
  bitfield is at `0x1C`; `m_bDisplayedSuperLowLOD` is bit 25
  (`0x02000000`). The ASI only writes that documented flag and the rendered
  counter.
  The pinned gta-reversed header confirms the same field order, the
  `m_bDisplayedSuperLowLOD` flag, and counter helpers in
  [`Entity/Entity.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Entity.h#L31-L119),
  [`Entity/Entity.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Entity.h#L180-L217).
* `LinkLods` increments the LOD parent's child count and assigns each HD
  entity's `m_pLod`, establishing the parent direction used by the adapter;
  see pinned [`FileLoader.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/FileLoader.cpp#L680-L724).
* The entity constructor initializes the LOD counters, and the renderer uses
  those counters in its visibility decisions; see pinned [`Entity.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Entity.cpp#L105-L145).
* HD model requests are per entity/model (`CStreaming::RequestModel`), not an
  atomic multi-child transaction; see pinned [`Streaming.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Streaming.cpp#L735-L790).
* The pinned renderer contains the defective `bool bAllLodsRendered = false;
  while (bAllLodsRendered)` loop and then removes a parent whenever it has a
  nonzero rendered-child count; see
  [`Renderer.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.cpp#L151-L201).
* Visibility/plugin callbacks and alpha-list rendering are documented in
  pinned [`VisibilityPlugins.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/VisibilityPlugins.cpp#L153-L230)
  and [`VisibilityPlugins.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/VisibilityPlugins.h#L79-L120).

## Patch safety

The ASI checks the executable PE as 32-bit image base `0x00400000` and the
Hoodlum marker `*(uint32_t*)0x401000 == 0x16197BE9` before touching code. It
then requires the exact five-byte `CRenderer::ProcessLodRenderLists`
prologue `51 53 55 56 57`, builds a trampoline for those five bytes, and writes
one `E9` detour. Any mismatch, invalid list pointer, or non-Hoodlum image
leaves the game unchanged. The prologue signature is also the convention used
by the public SA engine hook declaration
[`renderer.rs`](https://github.com/ghosty2004/sa-engine/blob/d66f65e1937516320d6f3cc6a6cab2a7671e018e/crates/sa-render/src/renderer.rs#L120-L128).

This is deliberately a prologue detour rather than an invented cooperative
E8 call-site patch: the pinned source registrations verify the function VA but
do not publish the caller's machine bytes. Runtime exact-byte verification is
therefore the fail-closed guard for the chosen strategy.

## Configuration

Place `lodfix.ini` beside the ASI:

```ini
[lodfix]
enable=1
mode=keep_parent
```

`enable=0` disables installation. `mode=keep_parent` enables the fix;
`mode=vanilla` deliberately leaves the original renderer untouched. Unknown
modes are treated as disabled.

## Build and tests

* `./ci-linux.sh` builds the header-only core with the requested C++17
  sanitizer flags, runs synthetic tests, and repeats the tests under C++20
  `-O3`.
* `./ci-msvc.sh Win32 Release` configures the ASI with the static CRT, runs
  Release CTest, and copies the Win32 `.asi` to `build/artifacts/`.
* The Win32 target exports `extern "C" __declspec(dllexport) void
  InitializeASI()` for Ultimate ASI Loader. No game files are modified.

## Risks and limitations

The patch is verified against the declared signature and image marker, but no
runtime GTA process was available in this source-only build environment. The
prologue bytes are consequently checked at install time, not independently
read from a supplied executable image here. Other executable versions,
including compact/Steam builds, are refused. A third-party mod that replaces
this same prologue before this ASI loads will also be refused rather than
silently overwritten. The parent fallback may be visible for a frame longer
while a missing child streams, which is the intentional hole-free tradeoff.

## Follow-up conflict audit

A targeted source audit of SilentPatch SA, Project2DFX SALodLights, SkyGfx, modloader,
CLEO 5, Widescreen Fix, and `gtaRenderHook` found no direct patch or hook of
`0x00553770–0x00553775` and no direct `ProcessLodRenderLists` call-site patch.
The complete table, source links, and semantic interactions are in
[`CONFLICT_AUDIT.md`](CONFLICT_AUDIT.md).

Important nearby interactions are non-overlapping:

- `gtaRenderHook` and SkyGfx patch later LOD/render hot-path sites at
  `0x553C78`, `0x553C9A`, `0x553CD1`, and `0x553CEC`; neither owns
  `0x553770`.
- Project2DFX's optional LOD preload requests and loads linked LOD models,
  reducing partial-streaming windows, but it does not touch the rendered-child
  counter or parent-selection code.
- CLEO 5 owns the separate game-process call site `0x0053E981`; this is not
  lodfix's renderer-function range. The existing telemetry module handles that
  shared site by decoding/chaining the live E8 target.

The audit read the relevant entrypoint/LOD files directly; GitHub indexed-search
rate limiting means this is a targeted audit rather than a proof over every vendor
file. No E8 migration was made: the pinned gta-reversed C++ source verifies the
`ConstructRenderList()` caller at source level but does not publish its machine
bytes. Inventing a caller signature would weaken the fail-closed guarantee.
The lodfix prologue still requires exact `51 53 55 56 57` bytes and the
Hoodlum marker.
