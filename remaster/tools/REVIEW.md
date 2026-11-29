# Hostile format review — satools and satex

Scope: static review of the supplied implementations, checked against the primary GTA Modding Wiki pages and gta-reversed/Microsoft/Khronos specifications. Line numbers below refer to the original input files. The copies under `fixed_satools` and `fixed_satex` contain the fixes and regression tests.

## Critical

### 1. BC7 mode 6 wrote and read the endpoint fields in the wrong order, and used the wrong interpolation weights
- **Location:** `satex/bc.py:149-175`.
- **Evidence:** Microsoft describes mode 6 as one subset, RGBA 7.7.7.7 plus one P-bit per endpoint and 16 four-bit indices ([BC7 mode reference](https://learn.microsoft.com/en-us/windows/win32/direct3d11/bc7-format-mode-reference)). The Khronos BPTC specification says endpoint data is ordered by endpoint pair and then component, and gives the 4-bit weights `0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64` ([EXT_texture_compression_bptc, Table M and interpolation](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_compression_bptc.txt)). The original code packed `R0,G0,B0,A0,R1,G1,B1,A1` and interpolated as `/15`.
- **Impact:** A conforming GPU decodes the author's blocks to different colors; the author's decoder merely hid the shared mistake.
- **Fix:** Pack/read `R0,R1,G0,G1,B0,B1,A0,A1`, use Khronos 6-bit interpolation weights, and add an independent bit-reader/decoder test that decodes encoder output without calling the production decoder.

### 2. DDS header flags and caps were non-conforming
- **Location:** `satex/dds.py:214`.
- **Evidence:** Microsoft defines `DDSD_MIPMAPCOUNT=0x20000`, `DDSD_LINEARSIZE=0x80000`, `DDSCAPS_COMPLEX=0x8`, and `DDSCAPS_MIPMAP=0x400000` ([DDS_HEADER](https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dds-header)). The original emitted `0x40000` (depth) for mipmaps, omitted the compressed linear-size flag, and omitted `COMPLEX` while setting only the mipmap cap.
- **Impact:** Strict DDS readers can reject or misclassify generated files.
- **Fix:** Emit the correct flags and caps; validate DX10 resource dimension/array fields and truncated mip payloads on read.

### 3. COL2/3 parsing mishandled alignment, face groups, and COL3 shadow meshes
- **Location:** `satools/col.py:118-140`.
- **Evidence:** The [Collision File](https://gtamods.com/wiki/Collision_File) specification says COL2+ offsets are relative to after the FourCC; vertices are compressed int16/128; vertex arrays may have 2-byte alignment padding; face groups precede the face array and are located via the group count immediately before faces; COL3's shadow mesh has its own vertex and face arrays and an explicit shadow-face count.
- **Impact:** Valid grouped/shadow collision models were rejected or decoded with shifted vertices/faces; isolated vertices were also inferred incorrectly.
- **Fix:** Infer vertex count while accounting for optional padding and groups, validate face indices, and decode exactly `nshadow` shadow faces with shadow padding checks. COL4's previously unreachable header increment was also corrected.

### 4. Scatter applied the stored SA quaternion as an active quaternion instead of conjugating it
- **Location:** `satools/cli.py:93-95,120-132`; parser records originate at `satools/ipl.py:66-68,79-81`.
- **Evidence:** The SA [INST](https://gtamods.com/wiki/INST) and [binary IPL](https://gtamods.com/wiki/Item_Placement) layouts specify quaternion order X,Y,Z,W and identical 40-byte binary fields. The reverse-engineered map continuation records the SA-specific fact that placement quaternions are stored conjugated/inverted ([SocomMapBuilder map continuation](https://github.com/FatalityDevelopment/SocomMapBuilder/blob/master/docs/gta-map-continuation.md)); gta-reversed's `CQuaternion`/`CMatrix::SetRotate` implementations provide the corresponding quaternion-to-matrix convention ([Quaternion](https://gta-reversed.github.io/gta-reversed/Quaternion_8h_source.html), [Matrix](https://github.com/gta-reversed/gta-reversed-modern/blob/e80afe41/source/game_sa/Core/Matrix.cpp)).
- **Impact:** Scatter normals and positions are mirrored in rotation for nontrivial instances.
- **Fix:** Keep disk values intact for round-tripping, but conjugate `(x,y,z,w)` to `(-x,-y,-z,w)` at the active right-handed transform boundary. Regression tests cover a +90° Z rotation in text and binary conventions.

## High

### 5. IDE `objs`/`tobj` count variants were guessed from record length, causing wrong flags for types 2 and 3
- **Location:** `satools/ide.py:61-70`.
- **Evidence:** The [OBJS](https://gtamods.com/wiki/OBJS) page gives the real layouts: type 1 `id,model,txd,meshCount,draw,flags`; type 2 has two draw distances and flags after them; type 3 has three; SA type 4 is `id,model,txd,draw,flags`. [TOBJ](https://gtamods.com/wiki/TOBJ) adds `TimeOn,TimeOff` after the same variant-specific prefix. SA statistics on the OBJS page show SA actually uses type 1 and type 4, while the parser should still correctly handle the documented count variants in custom assets.
- **Impact:** A type-2/3 record's `flags` became its second/third draw distance, corrupting downstream rule decisions.
- **Fix:** Parse `MeshCount` when it is 1/2/3 and place flags after that many draw-distance fields; otherwise parse SA type 4. Added tests for all four object forms and TOBJ.

### 6. Binary IPL CARS records were unpacked as twelve floats
- **Location:** `satools/ipl.py:83-88`.
- **Evidence:** [Item Placement binary CARS](https://gtamods.com/wiki/Item_Placement) specifies 3 floats followed by nine INT32 values (48 bytes): angle, vehicle ID, primary/secondary colors, force spawn, alarm, lock, and two unknown values. The original used `<12f`, changing integer bit patterns into meaningless decimals.
- **Impact:** Parked-car metadata was silently corrupted.
- **Fix:** Decode `<3f9i`; retain values as raw rows and enforce count × 48 ≤ remaining bytes.

### 7. IMG VER2's two WORDs were treated as one usable size
- **Location:** `satools/img.py:93-98`.
- **Evidence:** [IMG archive](https://gtamods.com/wiki/IMG_archive) specifies offset DWORD, **streaming size** WORD, **size in archive** WORD. The archive size is used when present; if streaming size is zero, the game falls back to it. The original always preferred streaming size, so compressed/non-identical entries were read with the wrong byte count.
- **Impact:** Reads can truncate or over-read an entry whose on-disk size differs from its streaming footprint.
- **Fix:** `IMGEntry.size` now uses archive size when nonzero and falls back to streaming size; bounds checks remain sector-based. Names and companion files are case-insensitive on Linux.

### 8. Toksvig adjustment used each normalized texel's length, defeating the variance signal
- **Location:** `satex/process.py:29-32`.
- **Evidence:** Toksvig's primary paper explains that the length of the **averaged** normal is the variation signal ([NVIDIA technical brief](https://developer.download.nvidia.com/whitepapers/2006/Mipmapping_Normal_Maps.pdf)); the standard variance term is `sigma²=(1-|mean N|)/|mean N|`. The original measured `normals` per-pixel after normalization, so its length was approximately one everywhere.
- **Impact:** Normal-map mip roughness was effectively not adjusted.
- **Fix:** Compute `f=|mean N|` for the supplied filtered level and apply `sqrt(roughness²+(1-f)/f)` with clamping.

## Medium

### 9. Malformed/truncated compressed data was not rejected cleanly
- **Location:** `satex/bc.py:85-114`, `satex/bc.py:161-177`, `satex/dds.py:218-235`; `satools/ipl.py:75-87` had weak count arithmetic.
- **Evidence:** Microsoft specifies fixed 4x4 BC blocks and fixed block sizes ([BC7 format](https://learn.microsoft.com/en-us/windows/win32/direct3d11/bc7-format)); Khronos gives the corresponding block addressing and size rule ([BPTC specification](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_compression_bptc.txt)).
- **Impact:** Short payloads raised incidental `IndexError` or returned short mip data; huge-but-truncated counts could reach allocation sites.
- **Fix:** Check required block payload before allocation/iteration, reject truncated DDS mips, and enforce binary IPL count × record-size against the remaining file.

### 10. Case-sensitive path probes broke valid mixed-case game installs on Linux
- **Location:** `satools/cli.py:32-35,101-105`, `satools/img.py:52-60`, and text path helpers.
- **Evidence:** GTA's data files and paths are named in the [gta.dat](https://gtamods.com/wiki/Gta.dat) examples and are consumed case-insensitively by the game ecosystem; Linux filesystem lookup itself is case-sensitive.
- **Impact:** `DATA/INFO.ZON`, `SURFINFO.DAT`, or a `.DIR` companion with different case was skipped even though the asset existed.
- **Fix:** Resolve each component/companion by `casefold()` before opening. Suffix scans were already case-insensitive.

## Verified without code changes

- Text INST order is `Id, ModelName, Flags/Interior, PosX/Y/Z, RotX/Y/Z/W, LOD`; the source is [INST](https://gtamods.com/wiki/INST). ENEX is the documented 18-field order at [ENEX](https://gtamods.com/wiki/ENEX); GRGE is the documented 11-field order at [GRGE](https://gtamods.com/wiki/GRGE). The parser preserves these non-INST rows in order rather than pretending to decode them.
- Binary IPL header is `bnry` + 18 DWORDs (76 bytes), with 40-byte INST records and 48-byte CARS records ([Item Placement](https://gtamods.com/wiki/Item_Placement)); stream LOD is an index into the parent text IPL ([Map system](https://gtamods.com/wiki/Map_system)).
- COL1 bounds are radius, center, min, max; COL2+ bounds are min, max, center, radius, and COL2+ offsets are relative to FourCC+4 ([Collision File](https://gtamods.com/wiki/Collision_File)).
- `surfinfo.dat` is not a 2-column file: gta-reversed documents SurfaceName, AdhesionGroup, TyreGrip, WetGrip, SkidMark, FrictionEffect, then the named behavior flags through BulletFx ([SurfaceInfo](https://gta-reversed.github.io/gta-reversed/structSurfaceInfo.html)). `parse_surfinfo` intentionally retains every token and does not silently drop later columns.
- `gta.dat` keywords include `IMG`, `IDE`, `COLFILE`, `IPL`, `MAPZONE`, `TEXDICTION`, `MODELFILE`, `SPLASH`, `HIERFILE`, and `EXIT` ([gta.dat](https://gtamods.com/wiki/Gta.dat)); `parse_gta_dat` preserves unknown keywords for forward compatibility.
- BC4/BC5 endpoint modes and 6-vs-8 palette values are implemented with the Khronos/D3D rule: endpoint 0 > endpoint 1 yields eight interpolated values; otherwise six plus 0 and 255 ([Khronos Data Format specification](https://registry.khronos.org/DataFormat/specs/1.4/dataformat.1.4.html)). DirectX normal +Y conversion is the required green-channel inversion, and ORM packing is R=AO, G=roughness, B=metal in `ingest.py:38-43`/`process.py:27-28`.
- The sRGB transfer functions use the standard 0.04045/12.92 and 0.0031308/1.055 piecewise constants; mip handling keeps albedo RGB in linear space and alpha unconverted. Alpha coverage uses a bounded binary search to remap each averaged mip toward the base binary coverage target.

## Verdict

**Original: fail for conforming asset interchange.** The original tests were insufficient because they tested shared BC7 and format assumptions. **Fixed copies: pass** the requested unittest discovery runs, including independent BC7 decoding and SA quaternion-convention regressions. No real GTA files were available in the assignment, so validation is specification/fixture-based rather than stock-archive population testing.
