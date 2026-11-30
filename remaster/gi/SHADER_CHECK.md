# Manual shader contract audit

## Verdict

**PASS for the source-level contract; SPIR-V compilation remains unverified.**
No GLSL compiler (`glslangValidator`, `glslc`, or `spirv-val`) is installed in
this environment. The CI script attempts `glslangValidator -V --target-env
vulkan1.2` for every module shader when available and otherwise emits a notice.

## Per-file audit

| file | stage/header | extensions required by source | result |
|---|---|---|---|
| `ddgi_probe_trace.rgen` | `#version 460` | `GL_EXT_ray_tracing`, `GL_GOOGLE_include_directive` | PASS; uses `traceRayEXT`, raygen built-ins, and include directives |
| `ddgi_probe_trace.rmiss` | `#version 460` | `GL_EXT_ray_tracing`, `GL_GOOGLE_include_directive` | PASS; uses ray payload and miss stage |
| `ddgi_probe_trace.rchit` | `#version 460` | `GL_EXT_ray_tracing`, `GL_EXT_scalar_block_layout`, `GL_EXT_nonuniform_qualifier`, `GL_GOOGLE_include_directive` | PASS; scalar scene buffers and runtime texture array indexing are explicitly enabled |
| `ddgi_probe_trace.rahit` | `#version 460` | same ray-hit extensions as closest-hit | PASS; alpha any-hit path is bounded and uses explicit sampler LOD-valid texture sampling |
| `ddgi_*.comp` | `#version 460` | `GL_GOOGLE_include_directive`; common enables `GL_EXT_nonuniform_qualifier` | PASS; compute shaders use image load/store only and do not need ray-tracing, ray-query, or scalar-block extensions |

`GL_EXT_ray_query` is not used anywhere and is intentionally not enabled.
`GL_EXT_scalar_block_layout` is only enabled in the two shaders that declare
scalar scene buffers. The shared C/C++ header has separate `__cplusplus` and
GLSL branches: C++ gets fixed-width structs/static layout assertions, while
GLSL gets `uvec4`/`vec4` aliases and the matching block declaration.

## Descriptor and binding audit

All declared descriptor sets are 0, 1, or 2; set 3 is absent. Within set 0,
bindings are unique: 0 TLAS, 1 samples, 2 config, 3/4 irradiance, 5/6 distance,
7 relocation, 8 classification, 9 sampler, 10 sky. Set 1 uses binding 0 for the
upstream camera block. Set 2 uses bindings 0..4 for the upstream scene buffers/
texture array. The C++ pass declares the same set-0 bindings, with relocation
visible to raygen+compute because probe position reads it and classification
compute-only. No declaration uses a binding outside the C++ descriptor map.

All storage image declarations use `rgba32f` for sample/irradiance/distance/
relocation and `r32f` for classification. The C++ pass uses
`ImageBufferFormat::RGBA32` and `ImageBufferFormat::R32` respectively. This is
a deliberate core-format fallback; the upstream device setup does not enable or
check `shaderStorageImageExtendedFormats`.

## Access, loops, and dispatch

No compute or raygen shader calls implicit-LOD `texture()`. Sampled `texture()`
occurs only in closest-hit/any-hit, where implicit LOD is valid for material
alpha/color. Probe update loops are bounded by `DDGI_RAYS_PER_PROBE` and break at
the configured ray count. Relocation loops are six fixed axes; cascade and
neighbor loops are fixed two-way loops. Dispatch dimensions match local sizes:
8x8 irradiance at 32x256, 8x8 distance/border at 64x512, and 64x1 relocation /
classification at 256x1. Ray launch is 256x16384.

## Known runtime validation limit

The manual pass cannot establish GLSL parser acceptance, SPIR-V interface
reflection, descriptor compatibility, Vulkan format feature support on a target
GPU, or ray-tracing pipeline creation. Those require the project shader compiler
and a Vulkan validation-enabled runtime.
