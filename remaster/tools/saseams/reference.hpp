#pragma once
#include <algorithm>
#include <cmath>
namespace saseams_ref { struct V { float x,y,z; }; inline V n(V a){float l=std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);return l>1e-8f?V{a.x/l,a.y/l,a.z/l}:V{0,0,1};} inline float weight(float h,float band){return std::clamp(1.f-h/std::max(band,1e-6f),0.f,1.f);} inline float angle(float nd,float fade){return std::clamp((nd-fade)/std::max(1.f-fade,1e-6f),0.f,1.f);} inline V rnm(V a,V b){a.z+=1;b.x=-b.x;b.y=-b.y;float d=a.x*b.x+a.y*b.y+a.z*b.z;return n(V{a.x*d/a.z-b.x,a.y*d/a.z-b.y,a.z*d/a.z-b.z});} }
