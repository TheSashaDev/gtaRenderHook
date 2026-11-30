#ifndef SASEAMS_SHARED_H
#define SASEAMS_SHARED_H
#ifdef __cplusplus
#include <cmath>
#include <cstddef>
namespace saseams { struct Vec3 { float x,y,z; }; struct Mat4 { float m[16]; }; struct DecalParamsGpu { Mat4 world_to_decal; float color[4]; float axis_fade[4]; float rough_ao[4]; }; struct BlendParamsGpu { float band_noise[4]; float ground_material[4]; }; static_assert(sizeof(Vec3)==12U,"Vec3 ABI"); static_assert(sizeof(Mat4)==64U&&sizeof(DecalParamsGpu)==112U&&offsetof(DecalParamsGpu, color)==64U&&offsetof(DecalParamsGpu, axis_fade)==80U&&offsetof(DecalParamsGpu, rough_ao)==96U,"DecalParams std140 ABI"); static_assert(sizeof(BlendParamsGpu)==32U,"BlendParams std140 ABI"); inline float clamp01(float x){return x<0?0:x>1?1:x;} inline Vec3 norm(Vec3 a){float l=std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);return l?Vec3{a.x/l,a.y/l,a.z/l}:Vec3{0,0,1};} inline Vec3 rnm(Vec3 a,Vec3 b){a.z+=1.f;b.x=-b.x;b.y=-b.y;float d=a.x*b.x+a.y*b.y+a.z*b.z;return norm(Vec3{a.x*d/a.z-b.x,a.y*d/a.z-b.y,a.z*d/a.z-b.z});} inline float band_weight(float h,float band){return clamp01(1.f-h/(band>1e-6f?band:1e-6f));} inline float angle_weight(float nd,float fade){return clamp01((nd-fade)/(1.f-fade));} }
#else
float saseams_clamp01(float x){return clamp(x,0.0,1.0);} vec3 saseams_safe_normalize(vec3 v){float l2=dot(v,v);return l2>1e-12?v*inversesqrt(l2):vec3(0.0,0.0,1.0);} vec3 saseams_rnm(vec3 a,vec3 b){a.z+=1.0;b.xy=-b.xy;float d=dot(a,b);return saseams_safe_normalize(a*d/a.z-b);} float saseams_band_weight(float h,float band){return saseams_clamp01(1.0-h/max(band,1e-6));} float saseams_angle_weight(float nd,float fade){return saseams_clamp01((nd-fade)/max(1.0-fade,1e-6));}
#endif
#endif
