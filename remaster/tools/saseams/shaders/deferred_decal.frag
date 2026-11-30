#version 460
#extension GL_GOOGLE_include_directive : enable
#include "../include/seam_shared.h"
layout(location=0) in vec2 v_uv;
layout(location=1) in vec3 v_world_pos;
layout(location=2) in vec3 v_world_normal;
layout(location=0) out vec4 o_albedo;
layout(location=1) out vec4 o_normal_rough_ao;
layout(set=0,binding=0) uniform sampler2D u_scene_albedo;
layout(set=0,binding=1) uniform sampler2D u_scene_normal;
layout(set=0,binding=2) uniform sampler2D u_decal_albedo;
layout(set=0,binding=3) uniform sampler2D u_decal_normal;
layout(set=0,binding=4) uniform sampler2D u_decal_mask;
layout(set=0,binding=5) uniform DecalParams { mat4 world_to_decal; vec4 color; vec4 axis_fade; vec4 rough_ao; } u;
void main(){
 vec3 box=u.world_to_decal*vec4(v_world_pos,1.0); if(any(greaterThan(abs(box.xyz),vec3(1.0)))) discard;
 vec2 duv=box.xy*.5+.5; vec4 mask=texture(u_decal_mask,duv); vec3 base=texture(u_scene_albedo,v_uv).rgb;
 vec3 dn=texture(u_decal_normal,duv).xyz*2.0-1.0; vec3 sn=texture(u_scene_normal,v_uv).xyz*2.0-1.0;
 float edge=min(min(1.0-abs(box.x),1.0-abs(box.y)),1.0-abs(box.z)); float ef=smoothstep(0.0,0.08,edge);
 float af=saseams_angle_weight(dot(normalize(v_world_normal),vec3(0,0,1)),u.axis_fade.x); float w=mask.a*ef*af;
 vec3 rn=normalize(saseams_rnm(sn,dn)); o_albedo=vec4(mix(base,texture(u_decal_albedo,duv).rgb*u.color.rgb,w),1.0);
 float rough=mix(1.0,u.rough_ao.x,w); float ao=mix(1.0,u.rough_ao.y,w); o_normal_rough_ao=vec4(rn*.5+.5,rough*ao);
}
