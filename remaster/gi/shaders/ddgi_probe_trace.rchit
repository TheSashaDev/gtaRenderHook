#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_16bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types_int16 : require
#extension GL_EXT_nonuniform_qualifier : enable
#extension GL_GOOGLE_include_directive : enable
#include "raycommon.glsl"
#include "ddgi_common.glsl"
struct DDGIPayload { vec4 radiance_distance; };
layout(location=0) rayPayloadInEXT DDGIPayload payload;
hitAttributeEXT vec2 attribs;
layout(binding=9,set=0) uniform sampler baseSampler;
layout(binding=0,set=2,scalar) buffer ScnDesc { sceneDesc i[]; } scnDesc;
layout(binding=1,set=2,scalar) buffer Vertices { Vertex v[]; } vertices[];
layout(binding=2,set=2) buffer Indices { uint16_t i[]; } indices[];
layout(binding=3,set=2) uniform texture2D textures[];
layout(binding=4,set=2,scalar) buffer MatDesc { MaterialDesc i[]; } matDesc;
void main() {
    uint obj=uint(scnDesc.i[gl_InstanceID].objId); uvec3 ind=uvec3(indices[nonuniformEXT(obj)].i[3u*uint(gl_PrimitiveID)],indices[nonuniformEXT(obj)].i[3u*uint(gl_PrimitiveID)+1u],indices[nonuniformEXT(obj)].i[3u*uint(gl_PrimitiveID)+2u]); Vertex v0=vertices[nonuniformEXT(obj)].v[ind.x]; Vertex v1=vertices[nonuniformEXT(obj)].v[ind.y]; Vertex v2=vertices[nonuniformEXT(obj)].v[ind.z]; vec3 b=vec3(1.0-attribs.x-attribs.y,attribs.x,attribs.y); vec2 tc=v0.uv.xy*b.x+v1.uv.xy*b.y+v2.uv.xy*b.z; MaterialDesc m=matDesc.i[scnDesc.i[gl_InstanceID].txtOffset+int(v0.material)]; vec3 c=decodeVertexColor(unpackUnorm4x8(floatBitsToUint(m.extras.w))).rgb; if(m.albedo_tex>=0)c*=decodeColorTexture(texture(sampler2D(textures[nonuniformEXT(uint(m.albedo_tex))],baseSampler),tc)).rgb; vec3 n=normalize(vec3(scnDesc.i[gl_InstanceID].transfoIT*vec4(v0.normals.xyz*b.x+v1.normals.xyz*b.y+v2.normals.xyz*b.z,0.0))); if(gl_HitKindEXT==gl_HitKindBackFacingTriangleEXT)n=-n; float sun=max(dot(n,normalize(sky_cfg.sunDir.xyz)),0.0)*1.0; bool backface=(gl_HitKindEXT==gl_HitKindBackFacingTriangleEXT); float hitDistance=max(gl_HitTEXT,0.0); vec3 radiance=backface?vec3(0.0):(c*(sky_cfg.skyColor.rgb+sun*sky_cfg.sunColor.rgb)+c*max(v0.emission,0.0)); payload.radiance_distance=vec4(radiance,backface?hitDistance*0.2:hitDistance);
}
