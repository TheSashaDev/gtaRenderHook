# Procedural object / plant research (GTA SA 1.0 US)

## Sources and confidence

* **Verified primary reverse-engineering source:** [gta-reversed
  `ProcObjectMan.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Plant/ProcObjectMan.cpp),
  [`ProcObjectMan.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Plant/ProcObjectMan.h),
  [`ProcSurfaceInfo.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Plant/ProcSurfaceInfo.cpp),
  and [`ProcSurfaceInfo.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/Plant/ProcSurfaceInfo.h).
  The repository explicitly targets SA 1.0 US; function-hook addresses are in
  the source comments.
* **Verified independent SDK cross-check:** [plugin-sdk `CPlantMgr.h`](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa/game_sa/CPlantMgr.h)
  independently confirms the plant-triangle/entity-cache layouts and plant
  data fields.
* **Verified surface linkage:** [gta-reversed `SurfaceInfos_c.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/SurfaceInfos_c.cpp)
  maps names to IDs and loads `data/surfinfo.dat`; `ProcSurfaceInfo_c::Init`
  resolves procobj names using that table.
* **Format cross-check:** [GTAMods DAT index](https://gtamods.com/wiki/DAT)
  and [SA game-directory index](https://gtamods.com/wiki/Game_directory_(SA))
  list `plants.dat` and `procobj.dat`. The old [community format reference](https://gtaforums.com/topic/980558-increase-foliage-draw-distance/)
  prints the procobj field comments. A standalone GTAMods
  `Procobj.dat` page was not available at the time of this research (the
  expected URL returned 404), so field semantics below are anchored to the
  executable-reimplementation source, not silently attributed to that page.

## `procobj.dat`: exact line format

The SA loader uses `sscanf_s` with exactly 14 whitespace-delimited values and
skips empty lines and lines whose first character is `#`:

```
SURFACE OBJECT SPACING MINDIST MINROT MAXROT MINSCL MAXSCL MINSCLZ MAXSCLZ ZOFFMIN ZOFFMAX ALIGN USEGRID
```

Every field and unit:

| field | source type / units | meaning (verified or qualification) |
|---|---|---|
| `SURFACE` | token | Name passed to `g_surfaceInfos.GetSurfaceIdFromName`; linkage is the material ID from `surfinfo.dat`. |
| `OBJECT` | token | Model name passed to `CModelInfo::GetModelInfo`. Missing model causes `Init` to return early. |
| `SPACING` | float, world metres/game units | Stored as `1/(spacing*spacing)`. Random mode therefore has expected count approximately `triangle area / spacing²`; grid mode steps by this value in X and Y. Must be positive. |
| `MINDIST` | float, world metres/game units | Loader clamps it to **at least 80.0**. `AddObjects` skips a triangle when its centre is closer than this squared distance to the camera; it is not an inter-object collision-spacing check in the current source. |
| `MINROT`, `MAXROT` | signed integer degrees in file; radians internally | Uniform random rotation range; source converts each endpoint with `DegreesToRadians`. |
| `MINSCL`, `MAXSCL` | unitless multiplier | Random XY scale. Source applies it to ordinary (non-building) objects; collision is not rescaled by this code. |
| `MINSCLZ`, `MAXSCLZ` | unitless multiplier | Random Z scale, applied with XY scale as above. |
| `ZOFFMIN`, `ZOFFMAX` | float, world metres/game units | Random offset from the model collision bounding-box minimum Z; source adds `zOffset - minBounding.z`. |
| `ALIGN` | integer flag (0/1 convention) | Nonzero means align object up-axis to the triangle normal. Sloped alignment allocates a static matrix; near-up normals use ordinary Z orientation. |
| `USEGRID` | integer flag (0/1 convention) | 0 uses random triangle sampling. Nonzero uses a rigid X/Y grid at `SPACING`. |

Random mode computes `normalMagnitude * 0.5 / spacing²`; because the cross
product magnitude is twice triangle area, this is area/spacing² before pool
failures. The random barycentric-looking offset is the exact source algorithm,
including its own `FIX_BUGS candidate` comment that points can fall outside the
triangle. Grid mode tests 2-D triangle inclusion and interpolates Z.

## Surface names / `surfinfo.dat` linkage

`SurfaceInfos_c::GetSurfaceIdFromName` contains the authoritative SA 1.0 US
name table. The complete names in source order are:

```
DEFAULT TARMAC TARMAC_FUCKED TARMAC_REALLYFUCKED PAVEMENT PAVEMENT_FUCKED GRAVEL FUCKED_CONCRETE PAINTED_GROUND
GRASS_SHORT_LUSH GRASS_MEDIUM_LUSH GRASS_LONG_LUSH GRASS_SHORT_DRY GRASS_MEDIUM_DRY GRASS_LONG_DRY GOLFGRASS_ROUGH GOLFGRASS_SMOOTH STEEP_SLIDYGRASS STEEP_CLIFF FLOWERBED MEADOW WASTEGROUND WOODLANDGROUND VEGETATION MUD_WET MUD_DRY DIRT DIRTTRACK SAND_DEEP SAND_MEDIUM SAND_COMPACT SAND_ARID SAND_MORE SAND_BEACH CONCRETE_BEACH ROCK_DRY ROCK_WET ROCK_CLIFF WATER_RIVERBED WATER_SHALLOW CORNFIELD HEDGE WOOD_CRATES WOOD_SOLID WOOD_THIN GLASS GLASS_WINDOWS_LARGE GLASS_WINDOWS_SMALL EMPTY1 EMPTY2 GARAGE_DOOR THICK_METAL_PLATE SCAFFOLD_POLE LAMP_POST METAL_GATE METAL_CHAIN_FENCE GIRDER FIRE_HYDRANT CONTAINER NEWS_VENDOR WHEELBASE CARDBOARDBOX PED CAR CAR_PANEL CAR_MOVINGCOMPONENT TRANSPARENT_CLOTH RUBBER PLASTIC TRANSPARENT_STONE WOOD_BENCH CARPET FLOORBOARD STAIRSWOOD
P_SAND P_SAND_DENSE P_SAND_ARID P_SAND_COMPACT P_SAND_ROCKY P_SANDBEACH P_GRASS_SHORT P_GRASS_MEADOW P_GRASS_DRY P_WOODLAND P_WOODDENSE P_ROADSIDE P_ROADSIDEDES P_FLOWERBED P_WASTEGROUND P_CONCRETE P_OFFICEDESK P_711SHELF1 P_711SHELF2 P_711SHELF3 P_RESTUARANTTABLE P_BARTABLE P_UNDERWATERLUSH P_UNDERWATERBARREN P_UNDERWATERCORAL P_UNDERWATERDEEP P_RIVERBED P_RUBBLE P_BEDROOMFLOOR P_KIRCHENFLOOR P_LIVINGRMFLOOR P_CORRIDORFLOOR P_711FLOOR P_FASTFOODFLOOR P_SKANKYFLOOR P_MOUNTAIN P_MARSH P_BUSHY P_BUSHYMIX P_BUSHYDRY P_BUSHYMID P_GRASSWEEFLOWERS P_GRASSDRYTALL P_GRASSLUSHTALL P_GRASSGRNMIX P_GRASSBRNMIX P_GRASSLOW P_GRASSROCKY P_GRASSSMALLTREES P_DIRTROCKY P_DIRTWEEDS P_GRASSWEEDS P_RIVEREDGE P_POOLSIDE P_FORESTSTUMPS P_FORESTSTICKS P_FORRESTLEAVES P_DESERTROCKS P_FORRESTDRY P_SPARSEFLOWERS P_BUILDINGSITE P_DOCKLANDS P_INDUSTRIAL P_INDUSTJETTY P_CONCRETELITTER P_ALLEYRUBISH P_JUNKYARDPILES P_JUNKYARDGRND P_DUMP P_CACTUSDENSE P_AIRPORTGRND P_CORNFIELD P_GRASSLIGHT P_GRASSLIGHTER P_GRASSLIGHTER2 P_GRASSMID1 P_GRASSMID2 P_GRASSDARK P_GRASSDARK2 P_GRASSDIRTMIX P_RIVERBEDSTONE P_RIVERBEDSHALLOW P_RIVERBEDWEEDS P_SEAWEED DOOR PLASTICBARRIER PARKGRASS STAIRSSTONE STAIRSMETAL STAIRSCARPET FLOORMETAL FLOORCONCRETE BIN_BAG THIN_METAL_SHEET METAL_BARREL PLASTIC_CONE PLASTIC_DUMPSTER METAL_DUMPSTER WOOD_PICKET_FENCE WOOD_SLATTED_FENCE WOOD_RANCH_FENCE UNBREAKABLE_GLASS HAY_BALE GORE RAILTRACK
```

Names not recognized by the map return `SURFACE_DEFAULT`; this tool does not
silently rename them. Whether the material creates plants/objects is a separate
boolean in `surfinfo.dat` (`ProcPlant` / `ProcObj`), loaded by
`SurfaceInfos_c::LoadSurfaceInfos`; a procobj row alone cannot make a material
stream procedural objects.

## Streaming, pools, frame work, and addresses

Verified SA 1.0 US facts from [`PlantMgr.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/PlantMgr.h),
[`PlantMgr.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/PlantMgr.cpp),
and the proc-object sources:

* `ProcObjectMan_c::LoadDataFile` reads `data\\procobj.dat`; `ProcessTriangleAdded`
  selects rows whose resolved surface ID equals the collision triangle material.
  `ProcessTriangleRemoved` destroys all rows attached to that triangle.
* `CPlantMgr` discovers collision entities within a **340.0 m** squared-radius
  stream window (`PROC_OBJECTS_MAX_DISTANCE`), keeps at most **40** collision
  entity-cache entries (`MAX_NUM_PROC_OBJECTS`), and processes collision triangles
  whose sample points are within **100.0 m** (`PLANTS_MAX_DISTANCE`) of the
  camera. `ProcObjectMan_c::Update` itself is a NOP; the per-frame work is in
  `CPlantMgr::Update` and `_ProcessEntryCollisionDataSections`.
* `ProcObjectMan_c` has **128** `ProcSurfaceInfo_c` slots and **512**
  `ProcObjectListItem` slots. `GetEntityFromPool` removes one list item; no
  item means no object. Each aligned sloped object consumes one of at most
  **200** allocated matrices (`m_numAllocatedMatrices` check). Ordinary
  procedural `CObject`s stop when `CObject::nNoTempObjects >= 150`; buildings
  follow their separate building pool. The tool conservatively uses 150 as its
  count refusal cap because a model's type is not knowable from a data-only
  file.
* The per-frame update increments a scan code and uses `nUpdateEntCache` at
  `0xC09171` and `nLocTriSkipCounter` at `0xC09170`; normal updates process one
  triangle modulo eight per pass, while the new-camera pre-update uses the
  all-triangles mask. The source uses `MAX_PLANTS` for the entity-cache cadence
  but does not define that macro in the retrieved file; no numeric cadence is
  asserted here.

Relevant addresses (all explicitly present as `StaticRef`/hook addresses in the
SA 1.0 US reversed source):

| item | address | evidence |
|---|---:|---|
| `g_procObjMan` | `0xBB7CB0` | `ProcObjectMan.h` |
| `ProcObjectMan_c::m_Objects` base (derived: object-man + 8 + 128×0x48) | `0xBBA0B8` | struct layout in `ProcObjectMan.h`; derived offset, not a separately published symbol |
| `CObject::nNoTempObjects` | `0xBB4A70` | `Entity/Object/Object.h` |
| `CPlantMgr::m_LocTrisTab[256]` | `0xC03A48` | `PlantMgr.h` |
| `CPlantMgr::m_ColEntCacheTab[40]` | `0xC08E48` | `PlantMgr.h` |
| `CProcObjectMan::Init/Update/LoadDataFile` hooks | `0x5A3EA0/0x5A3110/0x5A3140` | `ProcObjectMan.cpp` |
| `ProcSurfaceInfo::AddObjects/AddObject` hooks | `0x5A3850/0x5A32D0` | `ProcSurfaceInfo.cpp` |
| `CPlantMgr::Update` | `0x5DCFA0` | `PlantMgr.cpp` |

The source documents constants and addresses, but does **not** publish original
machine-code bytes for a safe limit patch. A future ASI is therefore not
included: there is no two-independent-source, byte-verified patch specification.
Changing `m_Objects`/`MAX_NUM_PROC_OBJECTS` also requires broader allocation and
streaming changes; merely changing one compare would not be verified safe.

## Separate grass/plant system (`plants.dat`)

`CPlantSurfPropMgr::LoadPlantsDat` reads one whitespace-delimited row with 18
fields and stops at `;the end`; lines starting with `;` are comments:

```
SURFACE PCDid SlotID ModelID UVoff R G B I VarI A SclXY SclZ SclVarXY SclVarZ WBendScl WBendVar Density
```

The field meanings/units are: surface name (same surface table), plant channel
0–2, renderer slot ID, model/texture IDs, RGBA bytes, intensity and intensity
variation bytes, XY/Z unitless scales and variations, wind-bending scale and
variation (unitless tuning values), and density (float, multiplied by triangle
area; cast to `uint16` for the per-triangle maximum). `plants.dat` controls the
GPU grass/plant renderer, not procobj model spawning. The reversed
[`PlantSurfPropMgr.cpp`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/PlantSurfPropMgr.cpp)
and [`PlantSurfPropMgr.h`](https://github.com/gta-reversed/gta-reversed/blob/7beed6d04dc4a113dcce06e096c1d432882896de/source/game_sa/PlantSurfPropMgr.h)
verify **57** allocated surface-property records and a **178**-entry surface-ID
pointer table. `CPlantMgr` separately has 256 location-triangle slots and 40
collision-entity cache slots. Plant rendering uses the 100 m plant processing
window and alpha distances 3 m / 60 m; it is not limited by the 512 procobj
entity list.

### Assumed / not claimed

The estimate in this repository assumes supplied surface area is already the
collision-triangle area in game square metres and sums rows independently. It
is not a frame-accurate world census. No claim is made that all model types
share the 150 temporary-CObject ceiling (buildings use another pool), that
`MINDIST` is an inter-object exclusion radius, or that increasing data-file
values can raise hard-coded draw/stream distances.
