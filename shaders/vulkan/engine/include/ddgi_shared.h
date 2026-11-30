#ifndef RH_DDGI_SHARED_H
#define RH_DDGI_SHARED_H

/* This file is intentionally valid in both C++ and GLSL.  The GPU ABI uses
 * only four-component vectors and uints, so every member is aligned to 16 B
 * under std140 and MSVC/GCC have the same offsets. */
#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
struct DDGI_UVec4 { std::uint32_t x, y, z, w; };
struct DDGI_Vec4 { float x, y, z, w; };
#define DDGI_STATIC_ASSERT static_assert
#else
#define DDGI_UVec4 uvec4
#define DDGI_Vec4 vec4
#define DDGI_STATIC_ASSERT static_assert
#endif

#define DDGI_CASCADE_COUNT 2u
#define DDGI_CASCADE0_X 32u
#define DDGI_CASCADE0_Y 8u
#define DDGI_CASCADE0_Z 32u
#define DDGI_CASCADE1_X 32u
#define DDGI_CASCADE1_Y 8u
#define DDGI_CASCADE1_Z 32u
#define DDGI_IRRADIANCE_SIDE 8u
#define DDGI_IRRADIANCE_INTERIOR_SIDE 6u
#define DDGI_DISTANCE_SIDE 16u
#define DDGI_DISTANCE_INTERIOR_SIDE 14u
#define DDGI_RAYS_PER_PROBE 256u
#define DDGI_HYSTERESIS 0.97f
#define DDGI_FAST_HYSTERESIS 0.25f
#define DDGI_PROBE_RELOCATION_MAX 1.5f
#define DDGI_PROBE_CLASSIFY_THRESHOLD 0.08f
#define DDGI_CASCADE1_SPACING 16.0f

#ifdef __cplusplus
struct alignas(16) DDGIConfigStd140 {
    DDGI_Vec4 origin_spacing0;       // xyz origin, w spacing
    DDGI_Vec4 origin_spacing1;       // xyz origin, w spacing
    DDGI_Vec4 sun_direction;         // xyz direction, w intensity
    DDGI_Vec4 sun_radiance;          // rgb sun radiance, a unused
    DDGI_Vec4 sky_radiance;          // rgb sky radiance, a unused
    DDGI_UVec4 probe_counts0;        // xyz dimensions, w scroll epoch
    DDGI_UVec4 probe_counts1;        // xyz dimensions, w flags
    DDGI_UVec4 atlas_info;           // irradiance W/H, distance W/H
    DDGI_UVec4 frame_info;            // frame, ray count, fast flag, reserved
};
DDGI_STATIC_ASSERT(sizeof(DDGI_Vec4) == 16, "DDGI_Vec4 ABI");
DDGI_STATIC_ASSERT(sizeof(DDGI_UVec4) == 16, "DDGI_UVec4 ABI");
DDGI_STATIC_ASSERT(offsetof(DDGIConfigStd140, origin_spacing0) == 0, "DDGI offset");
DDGI_STATIC_ASSERT(offsetof(DDGIConfigStd140, origin_spacing1) == 16, "DDGI offset");
DDGI_STATIC_ASSERT(offsetof(DDGIConfigStd140, sun_direction) == 32, "DDGI offset");
DDGI_STATIC_ASSERT(offsetof(DDGIConfigStd140, probe_counts0) == 80, "DDGI offset");
DDGI_STATIC_ASSERT(offsetof(DDGIConfigStd140, atlas_info) == 112, "DDGI offset");
DDGI_STATIC_ASSERT(sizeof(DDGIConfigStd140) == 144, "DDGI std140 size");
#else
/* GLSL sees the same declaration when a shader includes this file. */
struct DDGIConfigStd140 {
    DDGI_Vec4 origin_spacing0;
    DDGI_Vec4 origin_spacing1;
    DDGI_Vec4 sun_direction;
    DDGI_Vec4 sun_radiance;
    DDGI_Vec4 sky_radiance;
    DDGI_UVec4 probe_counts0;
    DDGI_UVec4 probe_counts1;
    DDGI_UVec4 atlas_info;
    DDGI_UVec4 frame_info;
};
#endif

#ifdef __cplusplus
#undef DDGI_STATIC_ASSERT
#endif
#endif
