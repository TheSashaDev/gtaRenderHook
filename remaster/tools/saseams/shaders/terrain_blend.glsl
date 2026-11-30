#version 460
#extension GL_GOOGLE_include_directive : enable
#include "../include/seam_shared.h"
layout(location=0) in vec3 v_world_pos;
layout(location=1) in vec3 v_world_normal;
layout(location=2) in vec2 v_uv;
layout(location=0) out vec4 o_color;
layout(location=1) out vec4 o_surface;
layout(set=0,binding=0) uniform sampler2D u_object_albedo;
layout(set=0,binding=1) uniform sampler2D u_ground_albedo;
layout(set=0,binding=2) uniform sampler2D u_object_normal;
layout(set=0,binding=3) uniform sampler2D u_ground_normal;
layout(set=0,binding=4) uniform sampler2D u_height_object;
layout(set=0,binding=5) uniform sampler2D u_height_ground;
layout(set=0,binding=6) uniform BlendParams { vec4 band_noise; vec4 ground_material; } u;
layout(set=0,binding=7) uniform sampler2D u_object_roughness;
layout(set=0,binding=8) uniform sampler2D u_ground_roughness;
float seam_height_weight(float h,float band,float ho,float hg){ float raw=saseams_band_weight(h,band); float heightmix=smoothstep(0.25,0.75,hg/(hg+ho+1e-5)); return raw*heightmix; }
void main(){ vec4 oa=texture(u_object_albedo,v_uv), ga=texture(u_ground_albedo,v_uv*u.band_noise.y); float ho=texture(u_height_object,v_uv).r; float hg=texture(u_height_ground,v_uv*u.band_noise.y).r; float n=texture(u_height_ground,v_uv*u.band_noise.z).g; float w=seam_height_weight(v_world_pos.z-u.band_noise.x,u.band_noise.w,ho+n*.15,hg); vec3 on=texture(u_object_normal,v_uv).xyz*2-1, gn=texture(u_ground_normal,v_uv*u.band_noise.y).xyz*2-1; o_color=vec4(mix(oa.rgb,ga.rgb,w),mix(oa.a,ga.a,w)); o_color.rgb*=mix(1.0,0.72,w); o_color.a=clamp(w,0,1); vec3 rn=normalize(mix(on,saseams_rnm(on,gn),w)); float rough=mix(texture(u_object_roughness,v_uv).r,texture(u_ground_roughness,v_uv*u.band_noise.y).r,w); o_surface=vec4(rn*.5+.5,rough); }
