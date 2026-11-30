# Vulkan integration contract

The pass chain is intentionally after temporal resolve and before the existing
Im2D quad:

1. Clear the histogram buffer to zero (a transfer/compute clear) and dispatch
   `exposure_histogram.comp` over the TAA output. Each 16x16 workgroup reduces
   into `sharedBins[256]`, then atomically merges those bins into the global
   SSBO.
2. Dispatch `exposure_reduce.comp` once. It rejects the configured low/high
   histogram tails, computes the weighted log2 average, clamps the target EV,
   and exponentially adapts with separate rising/falling speeds.
3. Downsample HDR through `bloom_downsample.comp`. The first level enables the
   Karis luminance weighting; later levels can disable it while retaining the
   normalized 13-tap footprint.
4. Upsample from the smallest bloom level through `bloom_upsample.comp`, using
   the 9-tap tent and `mix(base, base + low, intensity)`. This makes the bloom
   knob a lerp/energy control rather than an uncontrolled additive multiplier.
5. Dispatch `tonemap_grade.comp` over the TAA result. It applies exposure,
   threshold-free bloom, AgX by default (ACES when selected), then the identity
   32^3 LUT and optional effects. Its output is the only image sampled by the
   existing final Im2D quad.
6. Transition the output image to `ShaderReadOnly` with a compute-to-pixel
   barrier. Keep the swapchain render pass/present path unchanged.

## Binding table

All binding numbers are set 0 and are deliberately explicit so the descriptor
set can be assembled with `DescriptorGenerator::AddDescriptor(set,binding,
register,type,count,stages)`. Every shader also enables
`GL_GOOGLE_include_directive`; includes are relative to the shader file.

### `exposure_histogram.comp`

| binding | type | resource | access |
|---:|---|---|---|
| 0 | StorageTexture | TAA/HDR RGBA16 image | read |
| 1 | RWBuffer | 256 x uint histogram | atomic write |
| 2 | ROBuffer | min/max log2 and dimensions | read |

### `exposure_reduce.comp`

| binding | type | resource | access |
|---:|---|---|---|
| 0 | ROBuffer | histogram | read |
| 1 | RWBuffer | `{ev, initialized}` state | read/write |
| 2 | ROBuffer | percentile/adaptation parameters | read |

### `bloom_downsample.comp`

| binding | type | resource | access |
|---:|---|---|---|
| 0 | StorageTexture | previous HDR/mip image | read |
| 1 | StorageTexture | next bloom level | write |
| 2 | ROBuffer | first-mip/intensity/dimensions | read |

### `bloom_upsample.comp`

| binding | type | resource | access |
|---:|---|---|---|
| 0 | StorageTexture | lower bloom level | read |
| 1 | StorageTexture | current-resolution base | read |
| 2 | StorageTexture | output level | write |
| 3 | ROBuffer | intensity | read |

### `tonemap_grade.comp`

| binding | type | resource | access |
|---:|---|---|---|
| 0 | StorageTexture | TAA result | read |
| 1 | StorageTexture | bloom output/fallback | read |
| 2 | RWBuffer | adapted exposure state | read |
| 3 | StorageTexture | 32^3 identity/user LUT | read |
| 4 | StorageTexture | postfx output | write |
| 5 | ROBuffer | effect flags and knobs | read |

The fallback set must always bind valid resources. The reference pass creates a
1x1 source and bloom image, a zero exposure buffer, and an identity 32^3 LUT;
this avoids descriptor validation failures when a feature is disabled. The
configuration defaults are `PostFXEnabled=true`, auto-exposure/bloom/grading
true, and film effects false. Individual effect toggles are serialized in the
same `EngineConfigBlock` style as `DDGIEnabled`.

## Existing source anchors

* Merged post-TAA call: `rw_rh_engine_lib/rendering_loop/ray_tracing/RayTracingRenderer.cpp:285-295`.
* Existing final draw and render-pass end: `RayTracingRenderer.cpp:304-327`.
* TAA output transition: merged `TAAPass.cpp:200-211`.
* Descriptor and barrier idioms: merged `DeferredCompositionPass.cpp:101-233`.


The assembled-base patch adds the PostFX pass after TAA and passes the frame
format to select UNORM sRGB encoding. Runtime config is copied into the std140
`Params` UBO; `static_assert(sizeof(Params) == 64)` protects the GLSL layout.
The exposure state is a persistent RW buffer and is not recreated on ordinary
frames; output and 1x1 fallback resources are recreated on resize.

## Runtime color encoding

`SwapchainFrame.mImageFormat` is passed to `PostFXPass::Execute`. The pass emits
linear values for `*_SRGB` formats and HDR formats, relying on Vulkan's SRGB
attachment conversion for SRGB targets. For UNORM targets it emits the exact
piecewise sRGB OETF (`12.92*x` through `0.0031308`, then
`1.055*x^(1/2.4)-0.055`). There is no manual output-gamma setting.

## Legacy texture decode

The full TXD path maps A8R8G8B8/X8R8G8B8 to BGRA8 UNORM and DXT1/DXT3/DXT5 to
BC1/BC3 UNORM. RT/PBR color textures and packed vertex/material colors are
therefore decoded in shader code. Alpha remains unmodified for alpha testing;
ORM/specular maps remain raw. The raster fallback path is not changed.
