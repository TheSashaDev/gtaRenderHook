#ifndef RH_DDGI_COMMON_GLSL
#define RH_DDGI_COMMON_GLSL
#extension GL_EXT_nonuniform_qualifier : enable
#include "../include/ddgi_shared.h"
#ifndef DDGI_CONFIG_BINDING
#define DDGI_CONFIG_BINDING 2
#endif
#ifndef DDGI_IRR0_BINDING
#define DDGI_IRR0_BINDING 3
#endif
#ifndef DDGI_IRR1_BINDING
#define DDGI_IRR1_BINDING 4
#endif
#ifndef DDGI_DIST0_BINDING
#define DDGI_DIST0_BINDING 5
#endif
#ifndef DDGI_DIST1_BINDING
#define DDGI_DIST1_BINDING 6
#endif
#ifndef DDGI_RELOCATION_BINDING
#define DDGI_RELOCATION_BINDING 7
#endif
#ifndef DDGI_CLASSIFICATION_BINDING
#define DDGI_CLASSIFICATION_BINDING 8
#endif
#ifndef DDGI_SKY_BINDING
#define DDGI_SKY_BINDING 10
#endif
layout(binding=DDGI_CONFIG_BINDING,set=0) uniform DDGIBlock { DDGIConfigStd140 ddgi; };
layout(binding=DDGI_IRR0_BINDING,set=0,rgba32f) uniform image2D ddgi_irr0;
layout(binding=DDGI_IRR1_BINDING,set=0,rgba32f) uniform image2D ddgi_irr1;
layout(binding=DDGI_DIST0_BINDING,set=0,rgba32f) uniform image2D ddgi_dist0;
layout(binding=DDGI_DIST1_BINDING,set=0,rgba32f) uniform image2D ddgi_dist1;
layout(binding=DDGI_RELOCATION_BINDING,set=0,rgba32f) uniform image2D ddgi_relocation;
layout(binding=DDGI_CLASSIFICATION_BINDING,set=0,r32f) uniform image2D ddgi_classification;
#ifndef DDGI_NO_SKY
layout(binding=DDGI_SKY_BINDING,set=0) uniform SkyCfg { vec4 sunDir; vec4 sunColor; vec4 horizonColor; vec4 skyColor; } sky_cfg;
#endif

const float DDGI_PI=3.14159265358979323846;
const float DDGI_GOLDEN_ANGLE=2.39996322972865332;
const float DDGI_DISTANCE_EXPONENT=50.0;
const float DDGI_CRUSH_THRESHOLD=0.2;
const float DDGI_NORMAL_BIAS=0.2;
const float DDGI_VIEW_BIAS=0.8;
const float DDGI_SELF_SHADOW_BIAS=0.3;

uint DDGIProbeCount(uint cascade) { return cascade == 0u ? DDGI_CASCADE0_X*DDGI_CASCADE0_Y*DDGI_CASCADE0_Z : DDGI_CASCADE1_X*DDGI_CASCADE1_Y*DDGI_CASCADE1_Z; }
uvec3 DDGIProbeDims(uint cascade) { return cascade == 0u ? uvec3(DDGI_CASCADE0_X,DDGI_CASCADE0_Y,DDGI_CASCADE0_Z) : uvec3(DDGI_CASCADE1_X,DDGI_CASCADE1_Y,DDGI_CASCADE1_Z); }
uint DDGIProbeLinear(uvec3 p,uvec3 dims) { return (p.z*dims.y+p.y)*dims.x+p.x; }
uvec3 DDGIProbeCoord(uint index,uvec3 dims) { return uvec3(index%dims.x,(index/dims.x)%dims.y,index/(dims.x*dims.y)); }
uint DDGIWrapSigned(int v,uint n) { int m=int(n); int r=v%m; return uint(r<0?r+m:r); }
vec3 DDGIProbePosition(uint cascade,uint index) {
    uvec3 dims=DDGIProbeDims(cascade); uvec3 p=DDGIProbeCoord(index,dims);
    vec3 origin=cascade==0u?ddgi.origin_spacing0.xyz:ddgi.origin_spacing1.xyz;
    float spacing=cascade==0u?ddgi.origin_spacing0.w:ddgi.origin_spacing1.w;
    vec3 offset=ddgi.frame_info.z!=0u?vec3(0.0):imageLoad(ddgi_relocation,ivec2(index+(cascade==0u?0u:DDGIProbeCount(0u)),0)).xyz;
    return origin+(vec3(p)+vec3(0.5))*spacing+offset;
}
vec3 DDGISafeNormalize(vec3 v) { return dot(v,v)>1.0e-12 ? normalize(v) : vec3(0.0,0.0,1.0); }
vec2 DdgiOctEncode(vec3 normal) {
    normal=DDGISafeNormalize(normal); float denom=abs(normal.x)+abs(normal.y)+abs(normal.z); vec2 e=normal.xy/denom;
    if(normal.z<0.0) e=(1.0-abs(e.yx))*mix(vec2(-1.0),vec2(1.0),greaterThanEqual(e,vec2(0.0)));
    return e*0.5+0.5;
}
vec3 DdgiOctDecode(vec2 e) {
    vec2 f=e*2.0-1.0; vec3 n=vec3(f,1.0-abs(f.x)-abs(f.y));
    if(n.z<0.0) n.xy=(1.0-abs(n.yx))*mix(vec2(-1.0),vec2(1.0),greaterThanEqual(n.xy,vec2(0.0)));
    return DDGISafeNormalize(n);
}
// Convert an octahedral direction to an interior texel center.  The border is
// deliberately excluded from this map; it is populated by ddgi_border.comp.
ivec2 DDGIOctInteriorTexel(vec3 direction,uint interiorSide) {
    vec2 uv=DdgiOctEncode(direction);
    return ivec2(1)+clamp(ivec2(floor(uv*float(interiorSide))),ivec2(0),ivec2(int(interiorSide)-1));
}
vec2 DDGIAtlasCoord(uint cascade,uint probe,uint side,ivec2 localTexel) {
    uint tileX=probe%32u; uint tileY=probe/32u;
    return vec2(tileX*side+uint(localTexel.x),tileY*side+uint(localTexel.y));
}
uint DDGIProbeFromIrrTexel(uint cascade,ivec2 p) { return uint(p.x/8)+(uint(p.y/8))*32u; }
uint DDGIProbeFromDistanceTexel(uint cascade,ivec2 p) { return uint(p.x/16)+(uint(p.y/16))*32u; }
uint DDGIHash(uint x) { x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16); }
vec2 DDGIHash2(uint x) { return vec2(DDGIHash(x),DDGIHash(x+0x9e3779b9u))/4294967295.0; }
vec3 DDGIProbeRayDirection(uint sampleIndex,uint frame) {
    float count=float(max(ddgi.frame_info.y,1u));
    float z=1.0-2.0*(float(sampleIndex)+0.5)/count;
    float radius=sqrt(max(0.0,1.0-z*z));
    float frameRotation=6.28318530718*DDGIHash2(frame*977u+0x68bc21ebu).x;
    float a=DDGI_GOLDEN_ANGLE*float(sampleIndex)+frameRotation;
    vec3 d=vec3(radius*cos(a),radius*sin(a),z);
    // A second, deterministic rotation removes the fixed pole/seam pattern
    // while keeping trace and update direction generation bit-identical.
    vec2 r=DDGIHash2(frame*31337u+0x12345u);
    vec3 axis=DDGISafeNormalize(vec3(r.x*2.0-1.0,r.y*2.0-1.0,0.5));
    float c=cos(0.35+6.28318530718*r.x), s=sin(0.35+6.28318530718*r.x);
    return DDGISafeNormalize(d*c+cross(axis,d)*s+axis*dot(axis,d)*(1.0-c));
}
float DDGIWrapShading(vec3 probeToPoint,vec3 normal) { float w=(dot(DDGISafeNormalize(probeToPoint),DDGISafeNormalize(normal))+1.0)*0.5; return w*w+0.2; }
float DDGICrushWeight(float weight) { return weight<DDGI_CRUSH_THRESHOLD ? weight*weight*weight/(DDGI_CRUSH_THRESHOLD*DDGI_CRUSH_THRESHOLD) : weight; }
float DDGIChebyshev(float mean,float second,float distance,float bias) {
    if(distance<=mean+bias) return 1.0;
    float variance=max(second-mean*mean,0.0001); float delta=distance-mean;
    return clamp(variance/(variance+delta*delta),0.0,1.0);
}
vec3 DDGIGetCascadeIrradiance(vec3 worldPos,vec3 normal,vec3 viewDir,uint cascade) {
    float spacing=cascade==0u?ddgi.origin_spacing0.w:ddgi.origin_spacing1.w;
    vec3 origin=cascade==0u?ddgi.origin_spacing0.xyz:ddgi.origin_spacing1.xyz;
    vec3 biased=worldPos+(normal*DDGI_NORMAL_BIAS+viewDir*DDGI_VIEW_BIAS)*(0.75*spacing*DDGI_SELF_SHADOW_BIAS);
    vec3 grid=(biased-origin)/spacing-vec3(0.5); vec3 cell=floor(grid); vec3 f=clamp(grid-cell,vec3(0),vec3(1));
    uvec3 dims=DDGIProbeDims(cascade); vec3 accum=vec3(0); float total=0.0;
    for(uint z=0u;z<2u;++z) for(uint y=0u;y<2u;++y) for(uint x=0u;x<2u;++x) {
        uvec3 p=uvec3(DDGIWrapSigned(int(cell.x)+int(x),dims.x),DDGIWrapSigned(int(cell.y)+int(y),dims.y),DDGIWrapSigned(int(cell.z)+int(z),dims.z));
        uint id=DDGIProbeLinear(p,dims); uint global=id+(cascade==0u?0u:DDGIProbeCount(0u));
        vec3 pp=DDGIProbePosition(cascade,id); vec3 probeToPoint=biased-pp; float dist=length(probeToPoint); vec3 direction=dist>1e-5?probeToPoint/dist:normal;
        float tri=mix(1.0-f.x,f.x,float(x))*mix(1.0-f.y,f.y,float(y))*mix(1.0-f.z,f.z,float(z));
        vec3 irrDir=DDGISafeNormalize(normal); ivec2 iq=DDGIOctInteriorTexel(irrDir,DDGI_IRRADIANCE_INTERIOR_SIDE);
        ivec2 it=ivec2(DDGIAtlasCoord(cascade,id,DDGI_IRRADIANCE_SIDE,iq));
        vec3 irr=cascade==0u?imageLoad(ddgi_irr0,it).rgb:imageLoad(ddgi_irr1,it).rgb;
        ivec2 dq=DDGIOctInteriorTexel(direction,DDGI_DISTANCE_INTERIOR_SIDE); ivec2 dt=ivec2(DDGIAtlasCoord(cascade,id,DDGI_DISTANCE_SIDE,dq));
        vec2 moments=(cascade==0u?imageLoad(ddgi_dist0,dt):imageLoad(ddgi_dist1,dt)).rg;
        float visibility=DDGIChebyshev(moments.x,moments.y,dist,0.05*spacing);
        float backface=DDGIWrapShading(pp-biased,normal);
        float weight=DDGICrushWeight(max(0.0,tri)*backface*visibility);
        float state=imageLoad(ddgi_classification,ivec2(global,0)).r;
        if(state<2.0) weight=0.0;
        accum+=irr*weight; total+=weight;
    }
    return accum/max(total,0.0001);
}
vec3 DDGIGetIrradiance(vec3 worldPos,vec3 normal,vec3 viewDir) {
    float spacing0=ddgi.origin_spacing0.w; uvec3 dims0=DDGIProbeDims(0u);
    float inner=0.75*0.5*min(float(dims0.x),min(float(dims0.y),float(dims0.z)))*spacing0;
    float outer=0.5*min(float(dims0.x),min(float(dims0.y),float(dims0.z)))*spacing0;
    float t=clamp((length(worldPos-ddgi.origin_spacing0.xyz)-inner)/max(outer-inner,0.001),0.0,1.0);
    return mix(DDGIGetCascadeIrradiance(worldPos,normal,viewDir,0u),DDGIGetCascadeIrradiance(worldPos,normal,viewDir,1u),t);
}
#endif
