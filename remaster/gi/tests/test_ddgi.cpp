#include "ddgi_cpu_reference.hpp"
#include "ddgi_shared.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <utility>
using namespace ddgi::cpu;
static void approx(float a,float b,float eps) { assert(std::abs(a-b)<=eps); }
int main() {
    static_assert(DDGI_IRRADIANCE_SIDE == 8u);
    static_assert(DDGI_IRRADIANCE_INTERIOR_SIDE + 2u == DDGI_IRRADIANCE_SIDE);
    static_assert(DDGI_DISTANCE_SIDE == 16u);
    static_assert(DDGI_DISTANCE_INTERIOR_SIDE + 2u == DDGI_DISTANCE_SIDE);
    for(int i=0;i<10000;++i) {
        const float t=static_cast<float>(i)*0.61803398875f;
        const Vec3 n=normalize({std::sin(t)*0.7f,std::cos(t*1.7f),std::sin(t*0.37f)});
        const auto e=octEncode(n); const Vec3 r=octDecode(e); assert(dot(n,r)>0.9999f);
    }
    for (int i=0;i<6;++i) {
        const auto uv=octInteriorUV(i,5-i,6);
        assert(uv[0]>0.0f && uv[0]<1.0f && uv[1]>0.0f && uv[1]<1.0f);
    }
    assert(octInteriorTexel(0.0f,6)==0 && octInteriorTexel(0.99999f,6)==5);
    const std::pair<int,int> p00{1,1}; assert(borderSource(0,0)==p00);
    const std::pair<int,int> p77{6,6}; assert(borderSource(7,7)==p77);
    const std::pair<int,int> p30{3,1}; assert(borderSource(3,0)==p30);
    const auto idx=probeIndex(-1,-9,32,{32,8,32}); assert(idx==(7u*32u+31u));
    const auto weights=cascadeBlend(8.0f,4.0f,12.0f); approx(weights[0]+weights[1],1.0f,1e-6f); approx(weights[0],0.5f,1e-6f);
    approx(chebyshevVisibility(2.0f,4.25f,2.0f,0.01f),1.0f,1e-6f);
    assert(chebyshevVisibility(2.0f,4.25f,4.0f,0.0f)<1.0f);
    approx(wrapShading({0,0,1},{0,0,1}),1.2f,1e-6f);
    approx(crushWeight(0.1f),0.025f,1e-6f);
    float value=0.0f; for(int i=0;i<200;++i) value=hysteresis(value,1.0f,0.97f); assert(value>0.997f);
    const Vec3 env{2.0f,1.0f,0.5f}; const Vec3 normalized=normalizeIrradiance(irradianceFromConstantRadiance(env)); approx(normalized.x,env.x,1e-6f); approx(normalized.y,env.y,1e-6f); approx(normalized.z,env.z,1e-6f);
    for (std::uint32_t f=0; f<4; ++f) { Vec3 d=sphericalFibonacciDirection(f,256,1); approx(len(d),1.0f,1e-5f); }
    assert(dot(sphericalFibonacciDirection(0,256,0), sphericalFibonacciDirection(0,256,1)) < 0.999f);
    assert(powerCosineWeight({0,0,1},{0,0,1}) > powerCosineWeight({0,0,1},{1,0,0}));
    std::cout<<"DDGI CPU reference tests passed\n";
}
