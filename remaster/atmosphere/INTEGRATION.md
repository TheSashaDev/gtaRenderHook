# Integration plan for gtaRenderHook `remaster` (64-bit Vulkan path)

This module is **not** integrated by `gta_sa_render_hook/renderloop.cpp`. That file only records SA draw calls; `RenderTransparent()` and `RenderPostProcessing()` are empty. In the 64-bit Vulkan build the relevant path is:

1. `FramebufferLoop::Run(const FrameState&)` (`rw_rh_engine_lib/render_driver/framebuffer_loop.cpp`) acquires the swapchain image and calls `Renderer.Render(...)`.
2. `RayTracingRenderer::Render(const FrameState&, ...)` (`rw_rh_engine_lib/rendering_loop/ray_tracing/RayTracingRenderer.cpp`) updates the render-graph resources, calls `mPrimaryRaysPass->Execute(..., *state.Sky)`, composes the RT result, begins the forward render pass, and draws the fullscreen result.
3. `FrameState::Sky` points to `SkyState`, whose four-float arrays are `mSkyTopColor`, `mSkyBottomColor`, `mSunDir`, and `mAmbientColor` (`rw_rh_engine_lib/data_desc/frame_info.h`, `sky_state.h`). The existing `RTPrimaryRaysPass::Execute` copies these into `SkyCfg` and uploads it at set 0/binding 4.

The source list in `rw_rh_engine_lib/CMakeLists.txt` includes `rendering_loop/ray_tracing/RayTracingRenderer.cpp`, `RTPrimaryRaysPass.cpp`, `render_driver/framebuffer_loop.cpp`, and `data_desc/frame_info.cpp`. It does **not** include `gta_sa_render_hook/renderloop.cpp`; the SA render-driver executable target only contains `gta_sa_render_hook/render_driver/main.cpp` when the optional 32-bit-driver target is enabled. Do not add the passes to the obsolete render-loop callbacks.

## Resources and ABI

Create one atmosphere-pass owner beside `RayTracingRenderer` (or a render-graph resource owned by it), with persistent resources:

* transmittance: `rgba16f`, 256×64;
* multiple scattering: `rgba16f`, 32×32;
* sky-view: `rgba16f`, 192×108 (or 256×128 if the nonlinear horizon mapping still bands);
* aerial perspective: `rgba16f`, 32×32×32;
* base/detail noise: `r8`, 128³/32³;
* cloud target/history: half or quarter resolution, with motion/reprojection metadata.

The shaders in this module use set 0 independently per entry point. Do not bind the README's fictitious unified set-0 table to every pipeline. Existing engine convention is set 1/binding 0 for `CameraProperties`, a six-`mat4` read-only buffer. That block has std140 offsets 0, 64, 128, 192, 256, 320 and size 384 bytes. The current RT pass's set 0/binding 4 is `SkyCfg`, five `vec4`s: offsets 0, 16, 32, 48, 64 and size 80 bytes.

For atmosphere entry points use std140 blocks with vec4 packing (no scalar layout dependency):

| block | members | offsets | size |
|---|---|---:|---:|
| `AerialBlock` | `camera,haze,fog` | 0,16,32 | 48 |
| `AtmosphereBlock` | `planet,radii,rayleigh,mie,ozone` | 0,16,32,48,64 | 80 |
| `SkyAtmosphereBlock` | `camera,sun_dir,sun_radiance,haze` | 0,16,32,48 | 64 |
| `CloudBlock` | `sun,weather,camera,temporal` | 0,16,32,48 | 64 |
| `CompositeBlock` | `camera,exposure` | 0,16 | 32 |

Use `static_assert(sizeof(SkyCfg)==80); static_assert(offsetof(SkyCfg,sunDir)==0); ...` and equivalent assertions for every C++ upload struct. `SkyState` itself is five? No: it is four arrays (`4*4` floats each), so `sizeof(SkyState)==64`, with offsets 0/16/32/48. It is not the same object as `SkyCfg` (which has five arrays and is constructed in `RTPrimaryRaysPass.cpp`). Arrays of `float` in std140 have a 16-byte array stride; do not mirror them as tightly packed scalar arrays without padding.

## Per-frame ordering

* At initialization, create LUT/noise images, views, descriptor layouts, and samplers. Dispatch noise once. Rebuild transmittance and multiscatter only when physical atmosphere parameters change; sky-view when camera altitude/orientation, sun direction, radiance, or timecycle sky colors change. The transmittance compute shader uses `textureLod`, as required for compute/SPIR-V.
* In `RayTracingRenderer::Render`, after `rgResourcePool.Update(state)` and before `mPrimaryRaysPass->Execute`, update a compact atmosphere uniform buffer from `state.Sky`, SA timecycle, camera transform, weather, and exposure. Record compute dispatches and image barriers in the same command buffer or a dispatch submission waited by the render submission.
* Generate sky-view in camera-local coordinates. GTA SA is Z-up and 1 unit is 1 m: use `(x,y,z)` directly, set sea-level ground at `z=0`, and set the atmosphere sphere center to `(0,0,-6360000 m)` if using Earth-scale radii (`bottom=6360000 m`, `top=6460000 m`). Never pass a GTA camera position around `(0,0,0)` to a shader that assumes the planet center is `(0,0,0)`; either translate `P_atm = P_gta - planetCenter` once in the upload code, or consistently upload the explicit center and use it in all ray intersections. The fixed source uses the latter representation in its shared equations.
* Render clouds at 480×270 or lower (not an unqualified 960×540 guarantee), checkerboard/blue-noise jittered over time, then temporally accumulate and depth-aware upscale. Keep the fixed 32 view steps and six light steps as hard loop bounds; expose a quality mode of 16/24/32 view steps only after timestamp-query measurements.
* Apply aerial perspective to the RT/deferred result before the final fullscreen draw, not as an isolated sky color. For transparent/forward elements use the same aerial volume or a depth-aware equivalent. Add explicit compute→sample and sample→color-attachment barriers; the current renderer has hand-written barriers rather than a general render graph.
* Composite clouds and sky with premultiplied/coverage semantics: `C = cloud.rgb + cloud.transmittance * sky`, then apply aerial in-scatter and the renderer's exposure/tonemap once. Do not use `mix(sky, cloud.rgb, cloud.a)` if the cloud buffer stores non-premultiplied radiance and do not tonemap LUTs before this composite.

## RT miss shader

`fixed/shaders/sky.rmiss` samples the sky-view LUT using `textureLod` (ray-miss has no fragment derivatives), maps the world ray using the Hillaire nonlinear latitude parameterization, and adds the small sun disk. To wire it into the existing RT pipeline:

1. Keep set 0/binding 3 as the existing sampler-only `baseSampler` used by hit shaders.
2. Add set 0/binding 7 as a sampled-image descriptor (`texture2D sky_view_lut`) to `RTPrimaryRaysPass`'s descriptor generator and update it with the sky-view image view in `Execute`/resource setup. The fixed miss shader combines binding 7 with binding 3 via `sampler2D(...)`.
3. Retain set 0/binding 4 as the 80-byte `SkyCfg` buffer. The existing C++ `SkyCfg` upload already includes `sunDir`, `sunColor`, `horizonColor`, `skyColor`, and `ambientColor`; add explicit size/offset assertions.
4. Keep the sky-view image in shader-read-only layout for the ray-tracing dispatch, then transition it to the layout needed by the raster composite. Do not bind the module's set-0 atmospheric blocks into the RT set: each pipeline's descriptor set layout must match its own shader interface.

The LUT must be generated from the same `SkyState` values as `SkyCfg`. Preserve SA's timecycle art direction by using `mSkyTopColor`/`mSkyBottomColor` as a controlled artistic tint or horizon/top blend, `mSunDir` for the normalized light direction, `mAmbientColor` for cloud/aerial ambient, and explicit exposure. Keep physical Rayleigh/Mie coefficients stable across weather; do not silently rewrite them every frame. Blend the physical result toward timecycle colors with an artist-controlled factor, and retain the timecycle sun color as the disk control. This avoids a physically plausible but visibly incompatible replacement of SA's look.

## Budget and validation

At 1080p, the original 960×540×48 march plus an 8-step light march recursively evaluating procedural 4-octave/27-cell noise is not a credible 13 ms-budget estimate. The fixed shader samples the generated fields, uses 32 view steps and six bounded light steps, and still requires a timestamp query on an RTX 3060. Start at 480×270 with temporal accumulation and depth-aware upscale; drop to 320×180 or 16/24 steps when the frame budget is saturated. Measure LUT rebuilds separately from steady-state cloud/composite cost.

Compile every entry point with `glslangValidator -V` (and `--target-env vulkan1.2` if supported) before integration. This repository's `CMakeLists.txt` copies the shader tree and validator only for `gta_sa_render_driver`; it does not compile these module shaders automatically as part of `rw_rh_engine_lib`.

## Source references

* Hillaire, “A Scalable and Production Ready Sky and Atmosphere Rendering Technique” (EGSR 2020): <https://sebh.github.io/publications/egsr2020.pdf>; DOI landing page: <https://doi.org/10.1111/cgf.14050>.
* Hillaire reference implementation: <https://github.com/sebh/UnrealEngineSkyAtmosphere>.
* Actual 64-bit renderer path: <https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/rendering_loop/ray_tracing/RayTracingRenderer.cpp>, <https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/render_driver/framebuffer_loop.cpp>, <https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/data_desc/sky_state.h>, and <https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/CMakeLists.txt>.
