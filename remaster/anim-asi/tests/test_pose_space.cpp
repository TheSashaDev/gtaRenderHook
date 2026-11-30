#include <cassert>
#include <cmath>
#include "pose_space.hpp"
static bool close(float a,float b){return std::fabs(a-b)<1.0e-4f;}
int main(){
    using namespace pose_space; using V=Vec3;
    Mat34 p{}; p.pos={10,2,3}; p.right={0,1,0}; p.up={-1,0,0};
    Mat34 l{}; l.pos={2,0,0}; Mat34 c=compose(p,l);
    Mat34 r=relative(p,c); assert(close(r.pos.x,2)&&close(r.pos.y,0)&&close(r.pos.z,0));
    const V local{1,2,3}; const V world=toWorldPoint(p,local); const V back=toMatrixPoint(p,world);
    assert(close(back.x,local.x)&&close(back.y,local.y)&&close(back.z,local.z));
    Mat34 v{}; v.pos={5,6,7}; Mat34 root{}; root.pos={99,99,99}; stripRootMotion(root,v); assert(close(root.pos.x,5)&&close(root.pos.y,6)&&close(root.pos.z,7));
}
