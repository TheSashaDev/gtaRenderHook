# sahlod — offline San Andreas HLOD generator

`sahlod` builds static far models from the player's own GTA San Andreas copy.
It uses the game's normal IDE/IPL LOD relationship; no ASI, runtime hook, or
Rockstar asset is included.  Generated files are intended for a mod-loader
folder and the tool never overwrites input files.

## Usage

```bash
PYTHONPATH=../satools:../samesh:../sapipe:../sahlod python -m sahlod config.json
```

Example `config.json` (paths are relative to the config file):

```json
{
  "ide": ["data/maps/ganton/ganton.ide"],
  "ipl": ["data/maps/ganton/ganton.ipl"],
  "dff_dir": "models",
  "txd_dir": "models",
  "output": "build/sahlod",
  "grid_size": 300,
  "target_triangles": 3000,
  "draw_distance": 3000,
  "include_unlinked": false
}
```

The current writer emits platform-independent RenderWare 3.6 DFF geometry,
per-material batches, UV set 0, prelight colours, and an uncompressed PC TXD
container. If `txd_dir` is supplied, the tool decodes matching TXDs from the
player copy via the `satxd` decoder from `../sapipe` and writes those explicitly selected
pixels into the generated TXD; otherwise it writes an empty dictionary while
retaining source texture names. This keeps the repository free of Rockstar
files.

## SA LOD facts and limits (verified / assumed)

* **Verified from [INST](https://gtamods.com/wiki/INST)** and
  [Item Placement](https://gtamods.com/wiki/Item_Placement): SA text INST has
  `id, model, interior, xyz, quaternion, lod`; LOD is an index into the same
  INST block. Binary INST records are position (3 floats), quaternion (4
  floats), object id, interior, and LOD index. `satools` retains SA's
  conjugated quaternion and `sahlod` conjugates at the transform boundary.
* **Verified from [gta-reversed CEntity](https://gta-reversed.github.io/gta-reversed/Entity_8h_source.html):** an entity stores `m_nLodIndex`/`m_pLod`, `m_NumLodChildren`, and rendered-child state. This supports normal-child → LOD-parent links. The public source does **not** establish that arbitrary multi-level LOD chains are rendered safely, so this tool does not chain an old LOD to an HLOD; it rewrites HD rows to point at the new HLOD and leaves old rows intact.
* **Verified from [gta-reversed constants](https://gta-reversed.github.io/gta-reversed/constants_8h_source.html):** vanilla constants include `MAX_LOD_DISTANCE = 300.0f`; model-info storage is 20,000 entries in [ModelInfo.h](https://gta-reversed.github.io/gta-reversed/ModelInfo_8h_source.html), and streaming has 26,316 model-info records in [Streaming.h](https://gta-reversed.github.io/gta-reversed/Streaming_8h_source.html). The public [Draw distance](https://gtamods.com/wiki/Draw_distance) documentation describes normal objects through 299 and LODs from 300 through 3000 units. The 3000 upper bound is documented behavior, not a proved immutable renderer clamp; the default is therefore 3000 and values above it produce a warning in review rather than being silently used.
* **Verified from plugin-sdk/[CRenderer](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CRenderer.cpp):** vanilla render lists are 1000 visible LOD pointers, 1000 visible entities, and 50 super-LOD pointers. These are per-frame list capacities, not a safe total map-object budget.
* **Reported by community limit tools, not independently proved here:** 4096 INST entries/file and 14,000 IDE entries are common unpatched limits; [SA Limit Adjuster](https://gtamods.com/wiki/SA_Limit_Adjuster) documents 256 IPL files and 14,000 IDE entries. Binary IPL files contain absolute offsets and are not rewritten by this first writer. Streaming memory is build/configuration-dependent; generated reports estimate geometry bytes only and do not claim a universal memory cap.

## Clustering and safety

Existing LOD targets are selected by reverse references from INST `lod` indices.
`include_unlinked` additionally allows static `objs` rows with LOD-like draw
ranges. Dynamic IDE sections (`cars`, `peds`, `weap`, `anim`, `tobj`, `hier`),
models explicitly listed as `script_models`, DFF 2dfx extensions, and material
alpha/mask candidates are skipped. This is conservative detection: arbitrary
CLEO/script references cannot be discovered from plain IDE/IPL input.

Clusters are `(interior, floor(x/grid), floor(y/grid))`, default 300 m. Meshes
are transformed to world space with the SA quaternion convention, merged,
QEM-decimated through `samesh`, then recentered at the HLOD IPL position. The
report includes source/output triangle counts, vertices, material batches,
cluster bounds, and generated IDs. LOD-only models do not need collision for
visual rendering; no COL is emitted. Do not use generated HLODs as collision
models.

## Legal / operational note

The repository contains only code and synthetic tests. Run it against a copy of
your legally installed game; generated output may contain data derived from
that copy and must not be redistributed as Rockstar content.

Binary streaming IPL input is parsed for inventory/model-ID lookup, but this
writer does not rebuild binary IPL offsets. Supply a text IPL override when
link edits are required; the report marks binary inputs that were not emitted.

## Binary streaming IPLs and pairing

`binary_ipl.py` implements the documented `bnry` format. The header is 76
bytes: six counts followed by six `(absolute offset, unused size)` pairs.
INST records are exactly 40 bytes: `3f position`, `4f quaternion`, and `3i`
model ID, interior, and LOD. CARS records are retained as opaque bytes (the
workspace `satools` parser also uses 48-byte CARS records).

Sources:

- [GTAMods Item Placement — Binary Format](https://gtamods.com/wiki/Item_Placement#Binary_Format)
  documents the `bnry` header, six counts, offset/unused-size pairs, and the
  binary INST field order.
- [GTAMods Binary IPL](https://gta.fandom.com/wiki/Binary_IPL#File_Format)
  independently documents the 76-byte header and INST/CARS arrays.
- [gta-reversed `IplStore.h`](https://gta-reversed.github.io/gta-reversed/IplStore_8h_source.html#l16)
  exposes `CIplStore::AddIplSlot`, `FindIplSlot`, `GetIplName`, and `LoadIpl`.
- [gta-reversed `IplDef.h`](https://gta-reversed.github.io/gta-reversed/IplDef_8h_source.html#l11)
  shows the logical IPL name stored in `IplDef::name[18]`.
- [gta-reversed `IplStore.cpp`](https://gta-reversed.github.io/gta-reversed/IplStore_8cpp.html)
  documents `ExtractIPLNameFromPath` and the IPL store’s logical-name based
  loading path. [GTAMods Map System](https://gtamods.com/wiki/Map_system#Streaming_IPLs)
  documents the `_streamXX` naming convention and matching parent IPL.

The tool removes `_streamN` from a stream filename, case-insensitively, and
pairs the result with the configured text IPL basename. It also scans the
player’s `.img` files for stream IPL members. A binary row’s LOD index is
resolved against the paired text IPL INST array. Generated HLODs are appended
to the text IPL, and only the binary HD rows that reference a selected target
are patched to the new text-row index. `BinaryIPL.write` preserves untouched
header bytes, unknown sections, and all untouched records byte-for-byte; when
rows are appended it shifts later section offsets and updates the INST count.

Rewritten binary IPLs are emitted as loose files with the original member name,
for example `a_stream0.ipl`. This is intended for a mod-loader setup that
replaces an IMG member by matching archive-entry name; the tool never writes to
or repacks the player’s IMG. The output report lists `binary_ipl_outputs` and
`binary_ipl_unpaired`.

## Visibility semantics and safety policy (verified from implementation)

The following conclusions are from the actual implementation files, not only
headers or generated API pages. Line anchors below refer to the pinned
`7beed6d04dc4a113dcce06e096c1d432882896de` sources:

- `Renderer.cpp:112-128` (`AddEntityToRenderList`), `:151-201`
  (`ProcessLodRenderLists`), `:235-310` (`SetupMapEntityVisibility`),
  `:312-374` (`SetupEntityVisibility`), `:376-420`
  (`SetupBigBuildingVisibility`), and `:451-535` (`ScanSectorList` /
  `ScanBigBuildingList`).
- `Entity/Entity.cpp:112-145` (constructor/destructor), `:430-447`
  (`SetupBigBuilding`), and `:350-420` (`PreRender`/`SetupLighting`).
- `Streaming.cpp:145-185` (`AddLodsToRequestList`), `:660-695`
  (`RequestBigBuildings`), `:735-790` (`RequestModel`), and
  `:1360-1435` (`ProcessEntitiesInSectorList`).
- `IplStore.cpp:240-320` (`LoadIpl`) and `:570-625`
  (`SetupRelatedIpls`); `FileLoader.cpp:545-610` (`LinkLods`).


- [Renderer.cpp](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Renderer.cpp)
  (`AddEntityToRenderList`, `AddToLodRenderList`, `ProcessLodRenderLists`,
  `SetupMapEntityVisibility`, `SetupEntityVisibility`,
  `SetupBigBuildingVisibility`, `ScanSectorList`, and
  `ScanBigBuildingList`; see the function-address comments `0x5534B0`,
  `0x553710`, `0x553770`, `0x553F60`, `0x554230`, `0x554650`, `0x554840`,
  and `0x554B10`) is the source of the behavior below.
- [Entity/Entity.cpp](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Entity/Entity.cpp)
  (`SetupBigBuilding`, `PreRender`, `SetupLighting`, and the constructor/
  destructor) shows big-building flags, persistent streaming behavior, and
  entity lifecycle.
- [Streaming.cpp](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Streaming.cpp)
  (`AddLodsToRequestList`, `RequestBigBuildings`, `ProcessEntitiesInSectorList`,
  and `RequestModel`) shows request triggers and independent model requests.
### What happens with N LOD children

1. `CFileLoader::LinkLods` increments the LOD parent’s child count for each HD
   child. `SetupMapEntityVisibility` uses the HD child’s model draw distance,
   but computes `fDistance` from the LOD parent position when `GetLod()` is set.
   The child is considered directly visible only when it is loaded, on-screen,
   and not occluded. With more than one child, it is put on the LOD render list
   rather than immediately returned as visible. `m_nAlpha == 255` is what
   increments the parent’s `m_NumLodChildrenRendered` counter.
2. `SetupBigBuildingVisibility` processes the LOD parent after sector scanning.
   A parent with more than one child is deferred to the LOD render list. In the
   current implementation of `ProcessLodRenderLists`, the apparent
   “all children rendered” loop is initialized as `bool bAllLodsRendered = false`
   and then uses `while (bAllLodsRendered)`, so that loop does not execute.
3. The later pass clears the parent’s `m_bDisplayedSuperLowLOD` and removes its
   render-list entry whenever it has any rendered-child counter. If no child
   counter exists, it sets `m_bDisplayedSuperLowLOD = true`, marks distance
   fading when model alpha is not 255, and adds the parent to the render list.
   Therefore, under this checked implementation, **any rendered child can hide
   the fallback parent; a missing, off-screen, occluded, or independently
   unstreamed sibling can produce a hole**. This is not safe for a generated
   multi-child HLOD.
4. Fading is driven by `MAX_FADING_DISTANCE` (20 units in the renderer’s
   distance arithmetic), the model’s draw distance, and `m_nAlpha`. The child
   path marks `m_bDistanceFade` when it is inside the draw range with an already
   loaded object; the fallback path marks it when model alpha is not 255.
   `PreRender` runs the ordinary `Entity::PreRender` pass over visible LODs and
   entities, while `RenderFadingInEntities` enables vertex alpha and delegates
   material/entity fades to `CVisibilityPlugins::RenderFadingEntities`.

### Streaming behavior

HD children are not streamed as an atomic parent group. `ScanSectorList` calls
`SetupEntityVisibility` for each ordinary-sector entity. `ScanBigBuildingList`
then visits LOD-sector entities. `CStreaming::AddLodsToRequestList` iterates
LOD sectors and calls `ProcessEntitiesInSectorList`; that function checks each
entity independently, uses that entity’s own model draw distance, and calls
`RequestModel(entity->m_nModelIndex, ...)` independently. `RequestModel` then
requests that model’s TXD and optional IFP separately. The trigger is therefore
per model/entity distance and visibility, not distance to a generated HLOD as a
single stream bundle. `SetupEntityVisibility` does use the LOD parent position
for the HD child’s visibility distance, but the model request itself is still
per child.

### IPL/file relationship

[ IplStore.cpp ](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/IplStore.cpp)
shows that `LoadIpl` resolves each object’s LOD through the IPL entity-index
array and calls `obj->SetLod(...)` plus `GetLod()->AddLodChildren()`. Its
`SetupRelatedIpls` strips the parent filename to an IPL name, appends
`_stream`, matches all related stream `IplDef` names, assigns their shared
static entity-array index, and requests them. [FileLoader.cpp](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/FileLoader.cpp)
then links loaded buildings by the shared loaded-building index array.

Thus a big-building LOD may be referenced by HD entities in the parent text
IPL and its matching `_streamN` IPLs because those records are loaded into the
same related IPL entity array. This does **not** establish arbitrary linking
between unrelated IPL families: the stream must be a related `_streamN` member
of the same logical parent IPL. The generator therefore appends HLOD rows to
the parent text IPL and patches only binary stream rows paired to that parent.

### Enforced generator policy

Because the actual renderer requests children independently and the current
`ProcessLodRenderLists` fallback hides a multi-child parent after any child
renders, `sahlod` now refuses generated HLODs with more than one HD child. It
also retains the 300–3000 draw-distance validation and refuses invalid or
mixed-distance families. This is intentionally stricter than vanilla content;
it prevents HLOD overlap/holes rather than relying on undocumented behavior.
The generated report includes `hd_children` and `visibility_policy`.

This means the current offline writer is safe for single-child replacement
cases and for validating/rebuilding binary stream IPLs, but it will decline the
multi-child aggregation that motivated HLOD until a runtime-verified renderer
patch or a proven engine fix is available.

### Open risks

- The observed `while (bAllLodsRendered)` branch may be a known upstream
  reverse-engineering defect or a faithful representation of the shipped code;
  this tool treats the checked source literally and refuses multi-child output.
- Fade coefficients are verified in Renderer.cpp’s arithmetic, but the final
  material alpha interpolation is delegated to `CVisibilityPlugins` and was not
  reimplemented by this offline tool.
- IMG replacement still depends on the installed mod-loader honoring loose
  files by original archive-entry name.
