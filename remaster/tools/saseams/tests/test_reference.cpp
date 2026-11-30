#include "../reference.hpp"
#include <cassert>
#include <cmath>
using namespace saseams_ref;
int main(){
 assert(weight(-1,.5f)==1.f); assert(weight(.5f,.5f)==0.f); assert(weight(0.25f,.5f)>.49f&&weight(.25f,.5f)<.51f);
 assert(angle(1,.5f)==1.f); assert(angle(.5,.5f)==0.f); assert(angle(.75,.5f)>.49f);
 V x=rnm(n({.2f,.1f,.97f}),n({0.1f,-.2f,.97f})); float l=std::sqrt(x.x*x.x+x.y*x.y+x.z*x.z); assert(std::abs(l-1)<1e-5f);
 float a=weight(.2f,.5f),b=weight(.200001f,.5f);assert(std::abs(a-b)<1e-4f); return 0;
}
