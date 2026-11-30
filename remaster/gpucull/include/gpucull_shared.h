#ifndef GPUCULL_SHARED_H
#define GPUCULL_SHARED_H
/* Define GPUCULL_CPP for the C++ view. The GLSL view has no C++-only tokens. */
#ifdef GPUCULL_CPP
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
namespace gpucull {
struct Vec2 { float x; float y; };
struct alignas(16) Vec3 { float x; float y; float z; float w; Vec3(float a,float b,float c):x(a),y(b),z(c),w(0.0F){} };
struct alignas(16) Vec4 { float x; float y; float z; float w; Vec4(float a,float b,float c,float d):x(a),y(b),z(c),w(d){} Vec4(Vec3 a,float d):x(a.x),y(a.y),z(a.z),w(d){} };
struct Mat4 { float m[16]; };
struct alignas(16) Plane { float x; float y; float z; float d; Plane():x(0.0F),y(0.0F),z(0.0F),d(0.0F){} Plane(Vec4 v):x(v.x),y(v.y),z(v.z),d(v.w){} };
struct Rect { float x0; float y0; float x1; float y1; };
static_assert(sizeof(Vec2)==8U,"Vec2 ABI");
static_assert(sizeof(Vec3)==16U&&offsetof(Vec3,x)==0U&&offsetof(Vec3,w)==12U,"Vec3 ABI");
static_assert(sizeof(Vec4)==16U,"Vec4 ABI");
static_assert(sizeof(Mat4)==64U,"Mat4 ABI");
static_assert(sizeof(Plane)==16U&&offsetof(Plane,d)==12U,"Plane ABI");
static_assert(sizeof(Rect)==16U,"Rect ABI");
static Vec4 operator+(Vec4 a,Vec4 b){return Vec4{a.x+b.x,a.y+b.y,a.z+b.z,a.w+b.w};}
static Vec4 operator-(Vec4 a,Vec4 b){return Vec4{a.x-b.x,a.y-b.y,a.z-b.z,a.w-b.w};}
#define GC_VEC2 Vec2
#define GC_VEC3 Vec3
#define GC_VEC4 Vec4
#define GC_MAT4 Mat4
#define GC_PLANE Plane
#define GC_RECT Rect
#define GC_INT int
#define GC_UINT std::uint32_t
#define GC_FLOAT float
#define GC_MIN std::min
#define GC_MAX std::max
#define GC_CEIL std::ceil
#define GC_LOG2 std::log2
#else
#define GC_VEC2 vec2
#define GC_VEC3 vec3
#define GC_VEC4 vec4
#define GC_MAT4 mat4
#define GC_PLANE vec4
#define GC_RECT vec4
#define GC_INT int
#define GC_UINT uint
#define GC_FLOAT float
#define GC_MIN min
#define GC_MAX max
#define GC_CEIL ceil
#define GC_LOG2 log2
#endif

#ifdef GPUCULL_CPP
#define GC_FN inline
#else
#define GC_FN
#endif
GC_FN GC_VEC4 gc_mul(GC_MAT4 m, GC_VEC4 v)
{
#ifdef GPUCULL_CPP
 return GC_VEC4{m.m[0]*v.x+m.m[4]*v.y+m.m[8]*v.z+m.m[12]*v.w,m.m[1]*v.x+m.m[5]*v.y+m.m[9]*v.z+m.m[13]*v.w,m.m[2]*v.x+m.m[6]*v.y+m.m[10]*v.z+m.m[14]*v.w,m.m[3]*v.x+m.m[7]*v.y+m.m[11]*v.z+m.m[15]*v.w};
#else
 return m*v;
#endif
}
GC_FN GC_FLOAT gc_dot3(GC_VEC3 a,GC_VEC3 b)
{
#ifdef GPUCULL_CPP
 return a.x*b.x+a.y*b.y+a.z*b.z;
#else
 return dot(a,b);
#endif
}
GC_FN GC_VEC3 gc_xyz(GC_VEC4 v)
{
#ifdef GPUCULL_CPP
 return GC_VEC3{v.x,v.y,v.z};
#else
 return v.xyz;
#endif
}
GC_FN GC_VEC4 gc_norm_plane(GC_VEC4 v)
{
#ifdef GPUCULL_CPP
 GC_VEC3 n{v.x,v.y,v.z}; float l=std::sqrt(gc_dot3(n,n)); return GC_VEC4{v.x/l,v.y/l,v.z/l,v.w/l};
#else
 return v/length(v.xyz);
#endif
}
/* Gribb-Hartmann rows; near is row 2 for Vulkan's 0..1 clip depth. */
GC_FN void gc_extract_frustum(GC_MAT4 m,GC_PLANE planes[6])
{
#ifdef GPUCULL_CPP
 GC_VEC4 r0{m.m[0],m.m[4],m.m[8],m.m[12]},r1{m.m[1],m.m[5],m.m[9],m.m[13]},r2{m.m[2],m.m[6],m.m[10],m.m[14]},r3{m.m[3],m.m[7],m.m[11],m.m[15]};
#else
 GC_VEC4 r0=GC_VEC4(m[0][0],m[1][0],m[2][0],m[3][0]),r1=GC_VEC4(m[0][1],m[1][1],m[2][1],m[3][1]),r2=GC_VEC4(m[0][2],m[1][2],m[2][2],m[3][2]),r3=GC_VEC4(m[0][3],m[1][3],m[2][3],m[3][3]);
#endif
 planes[0]=gc_norm_plane(r3+r0); planes[1]=gc_norm_plane(r3-r0); planes[2]=gc_norm_plane(r3+r1); planes[3]=gc_norm_plane(r3-r1); planes[4]=gc_norm_plane(r2); planes[5]=gc_norm_plane(r3-r2);
}
GC_FN GC_FLOAT gc_plane_distance(GC_PLANE p,GC_VEC3 x)
{
#ifdef GPUCULL_CPP
 return p.x*x.x+p.y*x.y+p.z*x.z+p.d;
#else
 return dot(p.xyz,x)+p.w;
#endif
}
GC_FN GC_VEC3 gc_plane_normal(GC_PLANE p)
{
#ifdef GPUCULL_CPP
 return GC_VEC3{p.x,p.y,p.z};
#else
 return p.xyz;
#endif
}
GC_FN bool gc_sphere_in_frustum(GC_VEC3 c,GC_FLOAT radius,GC_PLANE planes[6])
{ for(GC_INT i=0;i<6;++i) if(gc_plane_distance(planes[i],c)<-radius) return false; return true; }
GC_FN bool gc_aabb_in_frustum(GC_VEC3 bmin,GC_VEC3 bmax,GC_PLANE planes[6])
{
 for(GC_INT i=0;i<6;++i){ GC_VEC3 n=gc_plane_normal(planes[i]);
#ifdef GPUCULL_CPP
  GC_VEC3 p{n.x>=0.0F?bmax.x:bmin.x,n.y>=0.0F?bmax.y:bmin.y,n.z>=0.0F?bmax.z:bmin.z};
#else
  GC_VEC3 p=GC_VEC3(n.x>=0.0?bmax.x:bmin.x,n.y>=0.0?bmax.y:bmin.y,n.z>=0.0?bmax.z:bmin.z);
#endif
  if(gc_plane_distance(planes[i],p)<0.0) return false; }
 return true;
}
/* A box touching/crossing near is returned as full-screen, never falsely culled. */
GC_FN GC_RECT gc_project_aabb(GC_VEC3 bmin,GC_VEC3 bmax,GC_MAT4 viewProj,GC_VEC2 viewport)
{
 GC_FLOAT minx=viewport.x,miny=viewport.y,maxx=0.0,maxy=0.0; bool nearTouch=false;
 for(GC_INT i=0;i<8;++i){
#ifdef GPUCULL_CPP
  GC_VEC3 p{(i&1)!=0?bmax.x:bmin.x,(i&2)!=0?bmax.y:bmin.y,(i&4)!=0?bmax.z:bmin.z};
#else
  GC_VEC3 p=GC_VEC3((i&1)!=0?bmax.x:bmin.x,(i&2)!=0?bmax.y:bmin.y,(i&4)!=0?bmax.z:bmin.z);
#endif
  GC_VEC4 c=gc_mul(viewProj,GC_VEC4(p,1.0)); if(c.w<=0.0001||c.z<=0.0001) nearTouch=true;
  if(c.w>0.0001){GC_FLOAT x=c.x/c.w*0.5F+0.5F,y=c.y/c.w*0.5F+0.5F;minx=GC_MIN(minx,x*viewport.x);miny=GC_MIN(miny,y*viewport.y);maxx=GC_MAX(maxx,x*viewport.x);maxy=GC_MAX(maxy,y*viewport.y);}
 }
#ifdef GPUCULL_CPP
 if(nearTouch) return GC_RECT{0.0F,0.0F,viewport.x,viewport.y};
 return GC_RECT{GC_MAX(0.0F,GC_MIN(viewport.x,minx)),GC_MAX(0.0F,GC_MIN(viewport.y,miny)),GC_MAX(0.0F,GC_MIN(viewport.x,maxx)),GC_MAX(0.0F,GC_MIN(viewport.y,maxy))};
#else
 if(nearTouch)return GC_RECT(0.0,0.0,viewport.x,viewport.y); return GC_RECT(clamp(minx,0.0,viewport.x),clamp(miny,0.0,viewport.y),clamp(maxx,0.0,viewport.x),clamp(maxy,0.0,viewport.y));
#endif
}
/* Pick the finest mip where an inclusive pixel span of max(width,height) covers
 * at most two texels per axis, so the four corner texels see the whole rect. */
GC_FN GC_INT gc_hzb_mip_from_rect_size(GC_FLOAT width,GC_FLOAT height,GC_INT mipCount)
{
 GC_FLOAT e=GC_MAX(width,height);
#ifdef GPUCULL_CPP
 GC_INT m=static_cast<GC_INT>(std::ceil(std::log2(std::max(1.0,static_cast<double>(e)))));
#else
 GC_INT m=GC_INT(ceil(log2(max(1.0,e))));
#endif
 return GC_MAX(0,GC_MIN(mipCount-1,m));
}
/* The shader view is used for the four-texel conservative test. */
#ifndef GPUCULL_CPP
GC_FN bool gc_hzb_occluded(sampler2D hzb,GC_RECT rect,GC_FLOAT objectNearest,GC_INT mip,bool reverseZ,GC_FLOAT bias)
{
 vec2 size=vec2(textureSize(hzb,mip));vec2 scale=exp2(vec2(float(mip)));vec2 lo=floor(rect.xy/scale),hi=floor(rect.zw/scale);vec2 a=(lo+vec2(0.5))/size,b=(hi+vec2(0.5))/size,c=vec2(b.x,a.y),d=vec2(a.x,b.y);
 float da=textureLod(hzb,clamp(a,vec2(0.0),vec2(1.0)),float(mip)).r,db=textureLod(hzb,clamp(b,vec2(0.0),vec2(1.0)),float(mip)).r,dc=textureLod(hzb,clamp(c,vec2(0.0),vec2(1.0)),float(mip)).r,dd=textureLod(hzb,clamp(d,vec2(0.0),vec2(1.0)),float(mip)).r;
 if(reverseZ)return objectNearest<min(min(da,db),min(dc,dd))-bias; return objectNearest>max(max(da,db),max(dc,dd))+bias;
}
#endif
GC_FN GC_INT gc_select_lod(GC_FLOAT distance,GC_FLOAT thresholds[8],GC_INT count)
{GC_INT lod=0;for(GC_INT i=1;i<8;++i)if(i<count&&distance>=thresholds[i])lod=i;return lod;}
#ifdef GPUCULL_CPP
} // namespace gpucull
#endif
#endif

