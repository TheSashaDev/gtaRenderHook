# Hostile DDGI review and fix log

Reviewed the complete `gi/` tree against Majercik et al. 2019 [JCGT
8(2)](https://jcgt.org/published/0008/02/01/) and Majercik et al. 2021 [JCGT
10(2)](https://jcgt.org/published/0010/02/01/), including the published
[production algorithm text](https://arxiv.org/html/2009.10796v3). Upstream API
comparisons used the `remaster` branch of
[`TheSashaDev/gtaRenderHook`](https://github.com/TheSashaDev/gtaRenderHook/tree/remaster),
especially [`RTAOPass.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/rendering_loop/ray_tracing/RTAOPass.cpp),
[`RTShadowsPass.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/rendering_loop/ray_tracing/RTShadowsPass.cpp),
[`RTSceneDescription.h`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/rendering_loop/ray_tracing/RTSceneDescription.h),
[`CameraDescription.h`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/rendering_loop/ray_tracing/CameraDescription.h),
and [`VulkanDeviceState.cpp`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rh_engine_lib/Engine/VulkanImpl/VulkanDeviceState.cpp).

## Findings

### Critical — the original shaders did not have a valid upstream ABI

`ddgi_probe_trace.rchit` redeclared the DDGI config block already declared by
`ddgi_common.glsl`, and used `existing_sky.*`, while upstream sky blocks are
named `SkyCfg` with `sunDir`, `sunColor`, `horizonColor`, and `skyColor`. This
was a compile/link or descriptor-layout failure, not a cosmetic mismatch. The
fixed shader has one config declaration and the upstream sky ABI. The relocation
image is also marked for raygen use in the C++ descriptor layout because
`DDGIProbePosition` reads it from raygen.

### Critical — optional storage-image formats were assumed without enabling the feature

The original C++ allocated `RGBA16`/`R16` while shaders forced `rgba16f`/`r16f`.
The upstream device setup does not enable/check
`shaderStorageImageExtendedFormats`; relying on those formats can fail pipeline
creation or validation on a legal device. The fixed pass uses core
`RGBA32`/`R32` images and matching `rgba32f`/`r32f` qualifiers. This costs more
memory but is a safe format choice in this API surface.

### High — octahedral texel centers were wrong

The original update/query path clamped to the six interior texels but decoded
`(texel + .5) / 8`, mixing the 6×6 interior with the 8×8 bordered tile. This
biased every direction and made border copies inconsistent with the actual
mapping. The fixed path maps encoded directions to interior texels using the
6×6 (or 14×14) denominator and keeps a one-texel border. Edge and corner border
sources are the nearest interior texel, matching the paper’s replicated-border
rule. CPU tests cover endpoints and border corners/edges.

### High — ray sampling was not the production algorithm

`DDGIUniformSphere` generated independently hashed uniform-sphere directions;
it was neither spherical Fibonacci nor a random rotation of that pattern. The
fixed `DDGIProbeRayDirection` uses spherical Fibonacci samples with a
per-frame deterministic rotation, and the exact same function is used by trace,
irradiance update, and distance update. CPU tests verify unit length and frame
rotation.

### High — irradiance and visibility updates discarded required weights

The original irradiance update used a uniform sphere and `max(dot(n, wi), 0)`
without the corrected spherical-Fibonacci direction function. Distance was a
plain unweighted mean, with no cosine power. The fixed update uses the paper’s
cosine irradiance weighting and `2*pi/N` integration scale. Distance moments use
power-cosine weighting with exponent 50 and store weighted mean and
mean-square. Backface hits record zero radiance and a shortened distance (0.2×),
as recommended by the production paper.

### High — the query was effectively nearest irradiance with no leak control

The original query ignored distance moments, relocation, classification, normal
and view bias, Chebyshev visibility, wrap shading, and small-weight crushing.
Its cascade blend was also an ad hoc per-cascade sum whose weights were not a
proper inner/outer transition. The fixed query implements:

* self-shadow bias `(normal*0.2 + view*0.8) * (0.75*spacing*0.3)`;
* trilinear interpolation over wrapped probe indices;
* replicated-border octahedral irradiance and directional distance lookup;
* Chebyshev visibility with a variance floor;
* smooth backface/wrap weight `square((dot+1)/2) + 0.2`;
* the continuous 0.2 crush curve; and
* one normalized blend from the fine cascade to the coarse cascade.

CPU tests cover Chebyshev, wrap, and crush math.

### High — relocation and classification were placeholders

The original relocation always moved in +Z when one center distance was small and
classification was only a boolean “inactive” flag. The fixed relocation samples
six axis directions, moves away from the nearest obstruction, and caps the
magnitude to `min(1.5, spacing*0.5)`. Classification records the six production
states (`Off`, `Sleeping`, `NewlyAwake`, `NewlyVigilant`, `Awake`, `Vigilant`)
and the query excludes Off/Sleeping probes.

### High — scrolling was absent and old atlas contents could leak

No CPU API changed origins, no cell snapping existed, and no scrolled-in slots
were reset. `DDGIPass::ScrollTo` now snaps both cascade origins to fine-grid
cells, increments the scroll epoch, and forces one zero-history update. That
update rewrites all interior slots before border/relocation/classification, so
scrolled-in slots do not retain old probe data. The caller must invoke it when
moving the camera tracking window.

### High — synchronization was incomplete

The original pass inserted barriers after trace and after irradiance, then ran
distance, border, relocation, and classification back-to-back. The fixed pass
has a barrier between every producer/consumer phase; all images stay in
`General`, matching the descriptor updates and storage-image declarations.
Dispatch dimensions were checked against each local size and atlas/probe extent.

### Medium — integration units were wrong in the supplied hunk

The atlas stores physical irradiance `E = integral(L cos(theta) dOmega)`, not
radiance and not `E/pi`. The old integration note claimed an already-normalized
atlas while its update shader stored `E`, and its sample hunk omitted the
Lambertian `/pi`. `INTEGRATION.md` now explicitly applies `E/pi` while leaving
existing albedo and `(1 - metallness)` composition factors intact. No gamma-5
or square-root encoding is used in the fixed tree, so no inverse perceptual
encode is silently missing.

### Medium — night behavior was underspecified

Probe miss now uses exactly the upstream sky buffer; closest-hit adds only the
upstream sun and material emission. There is no invented fallback daylight term:
zero night sky/sun values produce zero corresponding probe radiance. Point and
street lights still require an upstream representation to contribute to probe
rays; this is an integration limitation, not hidden behavior.

## API verification result

The C++ calls remain the upstream signatures documented in `API_CHECK.md`:
`DescriptorGenerator`, `DescSetUpdateBatch`, `CreatePipelineLayout`,
`CreateShader`, `CreateBuffer`, `CreateImageView`, `CreateSampler`,
`UpdateDescriptorSets`, `CreateRayTracingPipeline`, `CreateComputePipeline`,
`DispatchRays`, `DispatchCompute`, and `PipelineBarrier`. Set 1 and set 2 are
passed from `CameraDescription` and `RTSceneDescription` exactly as in the
upstream RT passes. The new `ScrollTo` method is local to `DDGIPass` and uses no
engine API.

## Verification limits

`ci-linux.sh` passes twice (normal and sanitizer builds, strict C++20 `-O3`).
`glslangValidator` is not installed here, and there is no Vulkan GPU/driver, so
SPIR-V compilation, descriptor reflection, storage-format support on a target
GPU, ray-tracing pipeline creation, and actual barriers remain to be validated
on a project checkout with the upstream include tree and validation layers.
