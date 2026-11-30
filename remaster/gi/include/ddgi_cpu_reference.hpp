#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

namespace ddgi::cpu {
struct Vec3 { float x{}, y{}, z{}; };
inline Vec3 add(Vec3 a, Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3 sub(Vec3 a, Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 mul(Vec3 a,float s) { return {a.x*s,a.y*s,a.z*s}; }
inline float dot(Vec3 a,Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline float len(Vec3 a) { return std::sqrt(dot(a,a)); }
inline Vec3 normalize(Vec3 a) { const float n=len(a); return n>1e-20f?mul(a,1.0f/n):Vec3{0,0,1}; }
inline float clamp01(float v) { return std::clamp(v,0.0f,1.0f); }

inline std::array<float,2> octEncode(Vec3 n) {
    n=normalize(n); const float denom=std::abs(n.x)+std::abs(n.y)+std::abs(n.z);
    float x=n.x/denom,y=n.y/denom;
    if(n.z<0.0f) { const float ox=x,oy=y; x=(1.0f-std::abs(oy))*(ox>=0?1.0f:-1.0f); y=(1.0f-std::abs(ox))*(oy>=0?1.0f:-1.0f); }
    return {x*0.5f+0.5f,y*0.5f+0.5f};
}
inline Vec3 octDecode(std::array<float,2> e) {
    float x=e[0]*2.0f-1.0f,y=e[1]*2.0f-1.0f; Vec3 n{x,y,1.0f-std::abs(x)-std::abs(y)};
    if(n.z<0.0f) { const float ox=n.x,oy=n.y; n.x=(1.0f-std::abs(oy))*(ox>=0?1.0f:-1.0f); n.y=(1.0f-std::abs(ox))*(oy>=0?1.0f:-1.0f); }
    return normalize(n);
}
// The atlas has a one-texel replicated border.  Interior coordinates are 0..N-1,
// while atlas coordinates are 1..N.  Sampling centers, rather than edges, avoids
// the systematic inward bias caused by using (interior+border) as the denominator.
inline int octInteriorTexel(float encoded, int interior) {
    if (interior <= 0) throw std::invalid_argument("zero octahedral resolution");
    return std::clamp(static_cast<int>(std::floor(clamp01(encoded)*static_cast<float>(interior))), 0, interior-1);
}
inline std::array<float,2> octInteriorUV(int x,int y,int interior) {
    if (x<0 || y<0 || x>=interior || y>=interior) throw std::out_of_range("oct interior texel");
    return {(static_cast<float>(x)+0.5f)/static_cast<float>(interior),(static_cast<float>(y)+0.5f)/static_cast<float>(interior)};
}
inline std::size_t wrapIndex(std::int64_t value,std::size_t count) {
    if(count==0) throw std::invalid_argument("zero probe dimension");
    const auto m=static_cast<std::int64_t>(count); const auto r=value%m;
    return static_cast<std::size_t>(r<0?r+m:r);
}
inline std::size_t probeIndex(std::int64_t x,std::int64_t y,std::int64_t z,
                              std::array<std::size_t,3> dims) {
    const auto xx=wrapIndex(x,dims[0]), yy=wrapIndex(y,dims[1]), zz=wrapIndex(z,dims[2]);
    return (zz*dims[1]+yy)*dims[0]+xx;
}
inline std::array<float,2> cascadeBlend(float distance,float inner,float outer) {
    if(outer<=inner) throw std::invalid_argument("invalid cascade band");
    const float t=clamp01((distance-inner)/(outer-inner)); return {1.0f-t,t};
}
inline float chebyshevVisibility(float mean,float secondMoment,float sampleDistance,float bias,float varianceFloor=0.0001f) {
    if(sampleDistance<=mean+bias) return 1.0f;
    const float variance=std::max(secondMoment-mean*mean,varianceFloor);
    const float d=sampleDistance-mean; return clamp01(variance/(variance+d*d));
}
inline float wrapShading(Vec3 probeToPoint, Vec3 normal) {
    const float w=(dot(normalize(probeToPoint),normalize(normal))+1.0f)*0.5f;
    return w*w+0.2f;
}
inline float crushWeight(float weight,float threshold=0.2f) {
    if (weight < 0.0f) return 0.0f;
    if (weight < threshold) return weight*weight*weight/(threshold*threshold);
    return weight;
}
inline float hysteresis(float oldValue,float newValue,float historyWeight,bool fastPath=false) {
    const float w=fastPath?0.0f:clamp01(historyWeight); return oldValue*w+newValue*(1.0f-w);
}
inline Vec3 irradianceFromConstantRadiance(Vec3 radiance) { return mul(radiance,3.14159265358979323846f); }
inline Vec3 normalizeIrradiance(Vec3 irradiance) { return mul(irradiance,1.0f/3.14159265358979323846f); }
inline std::pair<int,int> borderSource(int x,int y,int side=8,int interior=6) {
    if(side<interior+2 || x<0 || y<0 || x>=side || y>=side) throw std::out_of_range("border texel");
    const int lo=1,hi=interior;
    return {std::clamp(x,lo,hi),std::clamp(y,lo,hi)};
}
inline Vec3 rotateAroundZ(Vec3 v,float angle) { const float c=std::cos(angle),s=std::sin(angle); return {c*v.x-s*v.y,s*v.x+c*v.y,v.z}; }
// Spherical Fibonacci samples with a per-frame Cranley-Patterson rotation.  The
// same function is used for tracing and convolution so ray/texel correspondence
// is deterministic without a large direction table.
inline Vec3 sphericalFibonacciDirection(std::uint32_t ray,std::uint32_t count,std::uint32_t frame) {
    if(count==0) return {0,0,1};
    constexpr float golden=2.39996322972865332f;
    const float z=1.0f-2.0f*(static_cast<float>(ray)+0.5f)/static_cast<float>(count);
    const float r=std::sqrt(std::max(0.0f,1.0f-z*z));
    const float a=golden*static_cast<float>(ray)+6.28318530718f*std::fmod(static_cast<float>(frame)*0.754877666f,1.0f);
    return {r*std::cos(a),r*std::sin(a),z};
}
inline float powerCosineWeight(Vec3 texelDir,Vec3 rayDir,float exponent=50.0f) {
    return std::pow(std::max(0.0f,dot(normalize(texelDir),normalize(rayDir))),exponent);
}
enum class ProbeState : std::uint32_t { Off=0, Sleeping=1, NewlyAwake=2, NewlyVigilant=3, Awake=4, Vigilant=5 };
} // namespace ddgi::cpu
