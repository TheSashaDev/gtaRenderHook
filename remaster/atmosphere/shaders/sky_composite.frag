#version 450
#extension GL_GOOGLE_include_directive : enable
#include "../include/atmosphere_shared.h"
layout(location=0) out vec4 out_color; layout(location=0) in vec2 uv;
layout(binding=0,set=0) uniform sampler2D sky_view_lut; layout(binding=1,set=0) uniform sampler2D clouds; layout(binding=2,set=0) uniform sampler3D aerial;
layout(binding=3,set=0) uniform CompositeBlock { vec4 camera; vec4 exposure; } composite;
void main(){ vec3 sky=texture(sky_view_lut,uv).rgb; vec4 cloud=texture(clouds,uv); vec4 fog=texture(aerial,vec3(uv,composite.camera.w)); vec3 color=cloud.rgb+sky*(1.0-cloud.a); color=color*fog.a+fog.rgb; color=vec3(1.0)-exp(-max(color,vec3(0.0))*composite.exposure.x); out_color=vec4(color,1.0); }
