#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_GOOGLE_include_directive : enable
#include "ddgi_common.glsl"
struct DDGIPayload { vec4 radiance_distance; };
layout(location=0) rayPayloadInEXT DDGIPayload payload;
void main() { payload.radiance_distance=vec4(sky_cfg.skyColor.rgb,1000.0); }
