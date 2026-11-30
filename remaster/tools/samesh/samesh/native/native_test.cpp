#include "samesh_native.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <random>
#include <vector>
int main() {
  const float p[] = {0,0,0, 1,0,0, 0,1,0, 1,1,0};
  const uint32_t f[] = {0,1,2, 1,3,2};
  std::vector<uint32_t> oi(6); std::vector<float> op(12); uint32_t on=0; float err=0;
  assert(samesh_simplify(p,4,f,6,nullptr,nullptr,1,1,INFINITY,oi.data(),&on,op.data(),nullptr,nullptr,&err)==0);
  assert(on/3==2 && oi[0]<4 && oi[1]<4 && oi[2]<4);
  std::mt19937 rng(7); std::uniform_real_distribution<float> d(-1.f,1.f);
  for (int it=0; it<500; ++it) {
    uint32_t nv=1U+static_cast<uint32_t>(rng()%24U), nf=static_cast<uint32_t>(rng()%40U);
    std::vector<float> v(static_cast<size_t>(nv)*3U); for(float &x:v)x=d(rng);
    std::vector<uint32_t> x(static_cast<size_t>(nf)*3U); for(uint32_t &q:x)q=static_cast<uint32_t>(rng()%nv);
    std::vector<uint32_t> y(x.size()); std::vector<float> z(v.size()); uint32_t yc=0;
    int rc=samesh_simplify(v.data(),nv,x.data(),static_cast<uint32_t>(x.size()),nullptr,nullptr,nf/3U,1,INFINITY,y.data(),&yc,z.data(),nullptr,nullptr,&err);
    if(rc!=0){fprintf(stderr,"rc=%d err=%s nv=%u nf=%u\n",rc,samesh_last_error(),nv,nf); return 3;} assert(yc%3U==0); for(uint32_t q=0;q<yc;++q)assert(y[q]<nv);
    for(uint32_t q=0;q<yc;q+=3)assert(y[q]!=y[q+1]&&y[q+1]!=y[q+2]&&y[q]!=y[q+2]);
  }
  return 0;
}
