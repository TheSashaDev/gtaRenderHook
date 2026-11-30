#pragma once
#define GPUCULL_CPP
#include "../include/gpucull_shared.h"
#undef GPUCULL_CPP
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace gpucull {
struct Aabb { Vec3 min; Vec3 max; };
struct Instance { Aabb bounds; std::uint32_t bucket; std::uint32_t mesh; };
struct alignas(16) GpuInstance { Vec4 boundsMin; Vec4 boundsMax; std::uint32_t meshIndex; std::uint32_t drawBucket; std::uint32_t flags; std::uint32_t pad; };
struct alignas(16) GpuDrawMetadata { std::uint32_t indexCount; std::uint32_t firstIndex; std::int32_t vertexOffset; std::uint32_t pad; };
struct IndirectCommand { std::uint32_t indexCount; std::uint32_t instanceCount; std::uint32_t firstIndex; std::int32_t vertexOffset; std::uint32_t firstInstance; };
struct Camera { Mat4 viewProj{}; Vec2 viewport{}; bool reverseZ; float depthBias; };
struct HzbPushGpu { std::int32_t sourceExtent[2]; std::int32_t destinationExtent[2]; std::uint32_t reverseZ; };
struct CullPushGpu { Mat4 viewProj; Vec2 viewport; std::uint32_t instanceCount; std::uint32_t phase; std::uint32_t reverseZ; std::uint32_t mipCount; std::uint32_t maxPerBucket; std::uint32_t bucketCount; float depthBias; };
static_assert(sizeof(HzbPushGpu)==20U&&offsetof(HzbPushGpu,sourceExtent)==0U&&offsetof(HzbPushGpu,destinationExtent)==8U&&offsetof(HzbPushGpu,reverseZ)==16U,"HZB push ABI");
static_assert(sizeof(CullPushGpu)==100U&&offsetof(CullPushGpu,viewProj)==0U&&offsetof(CullPushGpu,viewport)==64U&&offsetof(CullPushGpu,instanceCount)==72U&&offsetof(CullPushGpu,depthBias)==96U,"cull push ABI");
struct DepthImage { int width; int height; std::vector<float> pixels; float &at(int x,int y){return pixels[static_cast<std::size_t>(y*width+x)];} float at(int x,int y) const{return pixels[static_cast<std::size_t>(y*width+x)];} };
struct Hzb { std::vector<DepthImage> levels; };
struct GpuVisibleIndex { std::uint32_t value; };
struct GpuCounter { std::uint32_t value; };
struct GpuReject { std::uint32_t value; };
struct CullResult { std::vector<IndirectCommand> commands; std::vector<std::uint32_t> visibleIndices; std::vector<std::uint32_t> drawCounts; std::vector<std::uint8_t> rejected; };

inline float depth_of(Aabb const &b,Mat4 const &m,bool reverseZ=false) {
    float d = reverseZ ? 0.0F : std::numeric_limits<float>::infinity();
    for (int i=0;i<8;++i) { Vec3 p{(i&1)?b.max.x:b.min.x,(i&2)?b.max.y:b.min.y,(i&4)?b.max.z:b.min.z}; Vec4 c=gc_mul(m,Vec4{p,1.0F}); if(c.w>0.0001F) d=reverseZ ? std::max(d,c.z/c.w) : std::min(d,c.z/c.w); }
    return d;
}
inline bool crosses_near(Aabb const &b,Mat4 const &m) {
    for(int i=0;i<8;++i){Vec3 p{(i&1)?b.max.x:b.min.x,(i&2)?b.max.y:b.min.y,(i&4)?b.max.z:b.min.z};Vec4 c=gc_mul(m,Vec4{p,1.0F});if(c.w<=0.0001F||c.z<=0.0001F)return true;}return false;
}
inline Hzb build_hzb(DepthImage const &base,bool reverseZ) {
    Hzb out; out.levels.push_back(base);
    while(out.levels.back().width>1 || out.levels.back().height>1) {
        DepthImage const &src=out.levels.back(); DepthImage dst{(src.width+1)/2,(src.height+1)/2,std::vector<float>(static_cast<std::size_t>(((src.width+1)/2)*((src.height+1)/2)))};
        for(int y=0;y<dst.height;++y)for(int x=0;x<dst.width;++x){float v=reverseZ?1.0F:0.0F;for(int oy=0;oy<2;++oy)for(int ox=0;ox<2;++ox){int sx=2*x+ox,sy=2*y+oy;if(sx<src.width&&sy<src.height){v=reverseZ?std::min(v,src.at(sx,sy)):std::max(v,src.at(sx,sy));}}dst.at(x,y)=v;}
        out.levels.push_back(std::move(dst));
    } return out;
}
inline bool hzb_occluded(Hzb const &hzb,Rect r,float nearest,bool reverseZ,float bias) {
    int mip=gc_hzb_mip_from_rect_size(std::max(0.0F,r.x1-r.x0+1.0F),std::max(0.0F,r.y1-r.y0+1.0F),static_cast<int>(hzb.levels.size())); DepthImage const &im=hzb.levels[static_cast<std::size_t>(mip)];
    auto sample=[&](float px,float py){int x=std::max(0,std::min(im.width-1,static_cast<int>(std::floor(px/std::exp2(static_cast<float>(mip))))));int y=std::max(0,std::min(im.height-1,static_cast<int>(std::floor(py/std::exp2(static_cast<float>(mip))))));return im.at(x,y);};
    float a=sample(r.x0,r.y0),b=sample(r.x1,r.y1),c=sample(r.x1,r.y0),d=sample(r.x0,r.y1); float q=reverseZ?std::min(std::min(a,b),std::min(c,d)):std::max(std::max(a,b),std::max(c,d));
    return reverseZ?nearest<q-bias:nearest>q+bias;
}
inline DepthImage rasterize_ground_truth(std::vector<Instance> const &instances,Camera const &cam) {
    DepthImage depth{static_cast<int>(cam.viewport.x),static_cast<int>(cam.viewport.y),std::vector<float>(static_cast<std::size_t>(cam.viewport.x*cam.viewport.y),cam.reverseZ?0.0F:1.0F)};
    Vec2 vp=cam.viewport; for(auto const &ins:instances){Rect r=gc_project_aabb(ins.bounds.min,ins.bounds.max,cam.viewProj,vp);float z=depth_of(ins.bounds,cam.viewProj,cam.reverseZ);int x0=std::max(0,std::min(depth.width-1,static_cast<int>(std::floor(r.x0))));int x1=std::max(0,std::min(depth.width-1,static_cast<int>(std::ceil(r.x1))));int y0=std::max(0,std::min(depth.height-1,static_cast<int>(std::floor(r.y0))));int y1=std::max(0,std::min(depth.height-1,static_cast<int>(std::ceil(r.y1))));if(crosses_near(ins.bounds,cam.viewProj))continue;for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)depth.at(x,y)=cam.reverseZ?std::max(depth.at(x,y),z):std::min(depth.at(x,y),z);}
    return depth;
}
inline bool truly_visible(Instance const &ins,Camera const &cam,DepthImage const &sceneDepth) {
    if(crosses_near(ins.bounds,cam.viewProj)) return true;
    Rect r=gc_project_aabb(ins.bounds.min,ins.bounds.max,cam.viewProj,cam.viewport);float z=depth_of(ins.bounds,cam.viewProj,cam.reverseZ);int x0=std::max(0,std::min(sceneDepth.width-1,static_cast<int>(std::floor(r.x0))));int x1=std::max(0,std::min(sceneDepth.width-1,static_cast<int>(std::ceil(r.x1))));int y0=std::max(0,std::min(sceneDepth.height-1,static_cast<int>(std::floor(r.y0))));int y1=std::max(0,std::min(sceneDepth.height-1,static_cast<int>(std::ceil(r.y1))));for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)if(std::abs(sceneDepth.at(x,y)-z)<0.0001F)return true;return false;
}
inline CullResult cull_phase(std::vector<Instance> const &ins,Camera const &cam,Hzb const &hzb,bool second,std::vector<std::uint8_t> const &previous,std::size_t buckets,std::size_t maxPerBucket) {
    CullResult out;out.commands.resize(buckets*maxPerBucket,IndirectCommand{});out.visibleIndices.reserve(ins.size());out.drawCounts.assign(buckets,0U);out.rejected.assign(ins.size(),0U);Plane planes[6];gc_extract_frustum(cam.viewProj,planes);
    for(std::size_t i=0;i<ins.size();++i){if(second && (i>=previous.size()||previous[i]==0U))continue;Instance const &v=ins[i];if(!gc_aabb_in_frustum(v.bounds.min,v.bounds.max,planes)){continue;}Rect r=gc_project_aabb(v.bounds.min,v.bounds.max,cam.viewProj,cam.viewport);bool occluded=!crosses_near(v.bounds,cam.viewProj)&&hzb_occluded(hzb,r,depth_of(v.bounds,cam.viewProj,cam.reverseZ),cam.reverseZ,cam.depthBias);if(occluded){out.rejected[i]=1U;continue;}if(v.bucket>=buckets||out.drawCounts[v.bucket]>=maxPerBucket)continue;std::uint32_t slot=out.drawCounts[v.bucket]++;out.visibleIndices.push_back(static_cast<std::uint32_t>(i));out.commands[v.bucket*maxPerBucket+slot]=IndirectCommand{36U,1U,0U,0,static_cast<std::uint32_t>(out.visibleIndices.size()-1U)};}
    return out;
}
inline CullResult two_phase(std::vector<Instance> const &ins,Camera const &cam,Hzb const &previousHzb,Hzb const &currentHzb,std::size_t buckets=4,std::size_t maxPerBucket=100000) {
    CullResult first=cull_phase(ins,cam,previousHzb,false,{},buckets,maxPerBucket);
    CullResult second=cull_phase(ins,cam,currentHzb,true,first.rejected,buckets,maxPerBucket);
    CullResult result=first;
    for(std::size_t j=0;j<second.visibleIndices.size();++j){std::uint32_t index=second.visibleIndices[j];std::size_t bucket=ins[index].bucket;if(bucket>=buckets||result.drawCounts[bucket]>=maxPerBucket)continue;std::uint32_t slot=result.drawCounts[bucket]++;result.visibleIndices.push_back(index);result.commands[bucket*maxPerBucket+slot]=IndirectCommand{36U,1U,0U,0,static_cast<std::uint32_t>(result.visibleIndices.size()-1U)};}
    return result;
}
} // namespace gpucull
static_assert(sizeof(gpucull::IndirectCommand)==20U,"VkDrawIndexedIndirectCommand ABI");
static_assert(offsetof(gpucull::IndirectCommand,indexCount)==0U&&offsetof(gpucull::IndirectCommand,instanceCount)==4U&&offsetof(gpucull::IndirectCommand,firstIndex)==8U&&offsetof(gpucull::IndirectCommand,vertexOffset)==12U&&offsetof(gpucull::IndirectCommand,firstInstance)==16U,"indirect offsets");
static_assert(sizeof(gpucull::GpuInstance)==48U&&offsetof(gpucull::GpuInstance,boundsMin)==0U&&offsetof(gpucull::GpuInstance,boundsMax)==16U&&offsetof(gpucull::GpuInstance,meshIndex)==32U&&offsetof(gpucull::GpuInstance,drawBucket)==36U&&offsetof(gpucull::GpuInstance,flags)==40U&&offsetof(gpucull::GpuInstance,pad)==44U,"std430 instance ABI");
static_assert(sizeof(gpucull::GpuDrawMetadata)==16U&&offsetof(gpucull::GpuDrawMetadata,indexCount)==0U&&offsetof(gpucull::GpuDrawMetadata,firstIndex)==4U&&offsetof(gpucull::GpuDrawMetadata,vertexOffset)==8U,"std430 metadata ABI");
static_assert(sizeof(gpucull::GpuVisibleIndex)==4U&&offsetof(gpucull::GpuVisibleIndex,value)==0U,"std430 visible ABI");
static_assert(sizeof(gpucull::GpuCounter)==4U&&offsetof(gpucull::GpuCounter,value)==0U,"std430 counter ABI");
static_assert(sizeof(gpucull::GpuReject)==4U&&offsetof(gpucull::GpuReject,value)==0U,"std430 reject ABI");
