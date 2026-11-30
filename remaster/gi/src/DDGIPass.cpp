#include "DDGIPass.h"
#include "rendering_loop/DescriptorGenerator.h"
#include "rendering_loop/DescriptorUpdater.h"
#include "rendering_loop/ray_tracing/CameraDescription.h"
#include "rendering_loop/ray_tracing/RTSceneDescription.h"
#include "rendering_loop/ray_tracing/utils.h"
#include <Engine/Common/IDeviceState.h>
#include <Engine/VulkanImpl/VulkanCommandBuffer.h>
#include <Engine/VulkanImpl/VulkanDeviceState.h>
#include <array>
#include <cstring>
#include <cmath>
#include <vector>
namespace rh::rw::engine {
enum ddgi_slots { ddgi_tlas=0, ddgi_samples=1, ddgi_config=2, ddgi_irr0=3, ddgi_irr1=4, ddgi_dist0=5, ddgi_dist1=6, ddgi_relocation=7, ddgi_classification=8, ddgi_sampler=9, ddgi_sky=10 };
static rh::engine::ImageMemoryBarrierInfo Transition(rh::engine::IImageBuffer *image) { return GetLayoutTransformBarrier(image,rh::engine::ImageLayout::Undefined,rh::engine::ImageLayout::General); }
DDGIPass::DDGIPass(const DDGIInitParams &params) : Device(params.Device),mScene(params.mScene),mCamera(params.mCamera) {
    using namespace rh::engine;
    DescriptorGenerator gen{Device};
    gen.AddDescriptor(0,ddgi_tlas,0,DescriptorType::RTAccelerationStruct,1,ShaderStage::RayGen|ShaderStage::RayHit)
       .AddDescriptor(0,ddgi_samples,0,DescriptorType::StorageTexture,1,ShaderStage::RayGen|ShaderStage::Compute)
       .AddDescriptor(0,ddgi_config,0,DescriptorType::ROBuffer,1,ShaderStage::RayGen|ShaderStage::RayHit|ShaderStage::Compute)
       .AddDescriptor(0,ddgi_irr0,0,DescriptorType::StorageTexture,1,ShaderStage::Compute)
       .AddDescriptor(0,ddgi_irr1,0,DescriptorType::StorageTexture,1,ShaderStage::Compute)
       .AddDescriptor(0,ddgi_dist0,0,DescriptorType::StorageTexture,1,ShaderStage::Compute)
       .AddDescriptor(0,ddgi_dist1,0,DescriptorType::StorageTexture,1,ShaderStage::Compute)
       .AddDescriptor(0,ddgi_relocation,0,DescriptorType::StorageTexture,1,ShaderStage::RayGen|ShaderStage::Compute)
       .AddDescriptor(0,ddgi_classification,0,DescriptorType::StorageTexture,1,ShaderStage::Compute)
       .AddDescriptor(0,ddgi_sampler,0,DescriptorType::Sampler,1,ShaderStage::RayHit|ShaderStage::RayAnyHit)
       .AddDescriptor(0,ddgi_sky,0,DescriptorType::ROBuffer,1,ShaderStage::RayGen|ShaderStage::RayHit|ShaderStage::RayMiss);
    mSetLayout=gen.FinalizeDescriptorSet(0,1); mDescSetAlloc=gen.FinalizeAllocator();
    std::array layouts={static_cast<IDescriptorSetLayout *>(mSetLayout),mCamera->GetSetLayout(),mScene->DescLayout()};
    mPipeLayout=Device.CreatePipelineLayout({.mSetLayouts=layouts});
    std::array passLayouts={static_cast<IDescriptorSetLayout *>(mSetLayout)};
    mSet=mDescSetAlloc->AllocateDescriptorSets({.mLayouts=passLayouts})[0];
    mSampler=Device.CreateSampler({});
    constexpr uint32_t irrW=256,irrH=2048,distW=512,distH=4096,totalProbes=DDGI_CASCADE0_X*DDGI_CASCADE0_Y*DDGI_CASCADE0_Z*2;
    mSamples=Create2DRenderTargetBuffer(Device,DDGI_RAYS_PER_PROBE,totalProbes,ImageBufferFormat::RGBA32); mSamplesView=Device.CreateImageView({mSamples,ImageBufferFormat::RGBA32,ImageViewUsage::RWTexture});
    for(uint32_t c=0;c<2;++c) { mIrradiance[c]=Create2DRenderTargetBuffer(Device,irrW,irrH,ImageBufferFormat::RGBA32); mIrradianceView[c]=Device.CreateImageView({mIrradiance[c],ImageBufferFormat::RGBA32,ImageViewUsage::RWTexture}); mDistance[c]=Create2DRenderTargetBuffer(Device,distW,distH,ImageBufferFormat::RGBA32); mDistanceView[c]=Device.CreateImageView({mDistance[c],ImageBufferFormat::RGBA32,ImageViewUsage::RWTexture}); }
    mRelocation=Create2DRenderTargetBuffer(Device,totalProbes,1,ImageBufferFormat::RGBA32); mRelocationView=Device.CreateImageView({mRelocation,ImageBufferFormat::RGBA32,ImageViewUsage::RWTexture}); mClassification=Create2DRenderTargetBuffer(Device,totalProbes,1,ImageBufferFormat::R32); mClassificationView=Device.CreateImageView({mClassification,ImageBufferFormat::R32,ImageViewUsage::RWTexture});
    mConfig.origin_spacing0={0,0,0,3}; mConfig.origin_spacing1={0,0,0,DDGI_CASCADE1_SPACING}; mConfig.sun_direction={0,0,1,1}; mConfig.sun_radiance={1,1,1,0}; mConfig.sky_radiance={0.1f,0.15f,0.25f,0}; mConfig.probe_counts0={DDGI_CASCADE0_X,DDGI_CASCADE0_Y,DDGI_CASCADE0_Z,0}; mConfig.probe_counts1={DDGI_CASCADE1_X,DDGI_CASCADE1_Y,DDGI_CASCADE1_Z,0}; mConfig.atlas_info={irrW,irrH,distW,distH}; mConfig.frame_info={0,DDGI_RAYS_PER_PROBE,1,0}; mConfigBuffer=Device.CreateBuffer({.mSize=sizeof(mConfig),.mUsage=BufferUsage::ConstantBuffer,.mFlags=BufferFlags::Dynamic,.mInitDataPtr=&mConfig});
    DescSetUpdateBatch{Device}.Begin(mSet).UpdateImage(ddgi_samples,DescriptorType::StorageTexture,{{ImageLayout::General,mSamplesView,nullptr}}).UpdateBuffer(ddgi_config,DescriptorType::ROBuffer,{{0,sizeof(mConfig),mConfigBuffer}}).UpdateImage(ddgi_irr0,DescriptorType::StorageTexture,{{ImageLayout::General,mIrradianceView[0],nullptr}}).UpdateImage(ddgi_irr1,DescriptorType::StorageTexture,{{ImageLayout::General,mIrradianceView[1],nullptr}}).UpdateImage(ddgi_dist0,DescriptorType::StorageTexture,{{ImageLayout::General,mDistanceView[0],nullptr}}).UpdateImage(ddgi_dist1,DescriptorType::StorageTexture,{{ImageLayout::General,mDistanceView[1],nullptr}}).UpdateImage(ddgi_relocation,DescriptorType::StorageTexture,{{ImageLayout::General,mRelocationView,nullptr}}).UpdateImage(ddgi_classification,DescriptorType::StorageTexture,{{ImageLayout::General,mClassificationView,nullptr}}).UpdateImage(ddgi_sampler,DescriptorType::Sampler,{{ImageLayout::ShaderReadOnly,nullptr,mSampler}}).UpdateBuffer(ddgi_sky,DescriptorType::ROBuffer,{{0,VK_WHOLE_SIZE,params.mSkyCfg}}).End();
    mTraceRayGen=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_probe_trace.rgen",.mEntryPoint="main",.mShaderStage=ShaderStage::RayGen}); mTraceMiss=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_probe_trace.rmiss",.mEntryPoint="main",.mShaderStage=ShaderStage::RayMiss}); mTraceAnyHit=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_probe_trace.rahit",.mEntryPoint="main",.mShaderStage=ShaderStage::RayAnyHit}); mTraceHit=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_probe_trace.rchit",.mEntryPoint="main",.mShaderStage=ShaderStage::RayHit});
    std::vector<ShaderStageDesc> stages{{ShaderStage::RayGen,mTraceRayGen,"main"},{ShaderStage::RayMiss,mTraceMiss,"main"},{ShaderStage::RayAnyHit,mTraceAnyHit,"main"},{ShaderStage::RayHit,mTraceHit,"main"}}; std::vector<RayTracingGroup> groups{{RTShaderGroupType::General,0u},{RTShaderGroupType::General,1u},{RTShaderGroupType::TriangleHitGroup,~0u,2u,3u,~0u}}; mTracePipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateRayTracingPipeline({.mLayout=mPipeLayout,.mShaderStages=stages,.mShaderGroups=groups}); auto sbt=mTracePipeline->GetShaderBindingTable(); mShaderBindTable=Device.CreateBuffer({.mSize=static_cast<uint32_t>(sbt.size()),.mUsage=BufferUsage::RayTracingShaderBindTable,.mFlags=BufferFlags::Dynamic}); auto *dst=static_cast<uint8_t *>(mShaderBindTable->Lock()); for(uint32_t g=0;g<groups.size();++g){std::memcpy(dst,sbt.data()+g*mTracePipeline->GetSBTHandleSizeUnalign(),mTracePipeline->GetSBTHandleSizeUnalign());dst+=mTracePipeline->GetSBTHandleSize();} mShaderBindTable->Unlock();
    mIrradianceShader=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_update_irradiance.comp",.mEntryPoint="main",.mShaderStage=ShaderStage::Compute});
    mIrradiancePipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateComputePipeline({.mLayout=mPipeLayout,.mShaderStage={.mStage=ShaderStage::Compute,.mShader=mIrradianceShader,.mEntryPoint="main"}});
    mDistanceShader=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_update_distance.comp",.mEntryPoint="main",.mShaderStage=ShaderStage::Compute}); mDistancePipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateComputePipeline({.mLayout=mPipeLayout,.mShaderStage={.mStage=ShaderStage::Compute,.mShader=mDistanceShader,.mEntryPoint="main"}});
    mBorderShader=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_border.comp",.mEntryPoint="main",.mShaderStage=ShaderStage::Compute}); mBorderPipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateComputePipeline({.mLayout=mPipeLayout,.mShaderStage={.mStage=ShaderStage::Compute,.mShader=mBorderShader,.mEntryPoint="main"}});
    mRelocateShader=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_relocate.comp",.mEntryPoint="main",.mShaderStage=ShaderStage::Compute}); mRelocatePipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateComputePipeline({.mLayout=mPipeLayout,.mShaderStage={.mStage=ShaderStage::Compute,.mShader=mRelocateShader,.mEntryPoint="main"}});
    mClassifyShader=Device.CreateShader({.mShaderPath="shaders/vulkan/engine/ddgi_classify.comp",.mEntryPoint="main",.mShaderStage=ShaderStage::Compute}); mClassifyPipeline=dynamic_cast<VulkanDeviceState &>(Device).CreateComputePipeline({.mLayout=mPipeLayout,.mShaderStage={.mStage=ShaderStage::Compute,.mShader=mClassifyShader,.mEntryPoint="main"}});
}
static void BindCompute(rh::engine::VulkanCommandBuffer *cmd,rh::engine::VulkanComputePipeline *pipe,rh::engine::IPipelineLayout *layout,rh::engine::IDescriptorSet *set,rh::engine::IDescriptorSet *camera,uint32_t x,uint32_t y){cmd->BindComputePipeline(pipe); std::array sets={set,camera}; cmd->BindDescriptorSets({.mPipelineBindPoint=rh::engine::PipelineBindPoint::Compute,.mPipelineLayout=layout,.mDescriptorSets=sets}); cmd->DispatchCompute({x,y,1});}
void DDGIPass::Execute(void *tlas, rh::engine::ICommandBuffer *cmd_buffer)
{
    using namespace rh::engine;
    auto *cmd=dynamic_cast<VulkanCommandBuffer *>(cmd_buffer);
    std::array accelInfo={AccelStructUpdateInfo{tlas}};
    Device.UpdateDescriptorSets({.mSet=mSet,.mBinding=ddgi_tlas,.mDescriptorType=DescriptorType::RTAccelerationStruct,.mASUpdateInfo=accelInfo});
    mConfig.frame_info.x=mFrame++; mConfig.frame_info.z=mFastConverge?1u:0u; mConfigBuffer->Update(&mConfig,sizeof(mConfig));
    if(!mImagesInitialized) { std::array bars={Transition(mSamples),Transition(mIrradiance[0]),Transition(mIrradiance[1]),Transition(mDistance[0]),Transition(mDistance[1]),Transition(mRelocation),Transition(mClassification)}; cmd->PipelineBarrier({.mSrcStage=PipelineStage::Host,.mDstStage=PipelineStage::Transfer,.mImageMemoryBarriers=bars}); mImagesInitialized=true; }
    std::array sets={static_cast<IDescriptorSet *>(mSet),mCamera->GetDescSet(),mScene->DescSet()}; cmd->BindDescriptorSets({.mPipelineBindPoint=PipelineBindPoint::RayTracing,.mPipelineLayout=mPipeLayout,.mDescriptorSets=sets}); cmd->BindRayTracingPipeline(mTracePipeline);
    uint32_t handle=mTracePipeline->GetSBTHandleSize(); cmd->DispatchRays({.mRayGenBuffer=mShaderBindTable,.mRayGenOffset=0,.mRayGenSize=handle,.mMissBuffer=mShaderBindTable,.mMissOffset=handle,.mMissStride=handle,.mMissSize=handle,.mHitBuffer=mShaderBindTable,.mHitOffset=2*handle,.mHitStride=handle,.mHitSize=handle,.mCallableBuffer=nullptr,.mCallableOffset=0,.mCallableStride=0,.mCallableSize=0,.mX=DDGI_RAYS_PER_PROBE,.mY=DDGI_CASCADE0_X*DDGI_CASCADE0_Y*DDGI_CASCADE0_Z*2,.mZ=1});
    auto phaseBarrier=[&](){ cmd->PipelineBarrier({.mSrcStage=PipelineStage::RayTracing,.mDstStage=PipelineStage::ComputeShader,.mMemoryBarriers={{{MemoryAccessFlags::MemoryWrite,MemoryAccessFlags::MemoryRead}}}}); };
    auto computeBarrier=[&](){ cmd->PipelineBarrier({.mSrcStage=PipelineStage::ComputeShader,.mDstStage=PipelineStage::ComputeShader,.mMemoryBarriers={{{MemoryAccessFlags::MemoryWrite,MemoryAccessFlags::MemoryRead}}}}); };
    phaseBarrier(); BindCompute(cmd,mIrradiancePipeline,mPipeLayout,mSet,mCamera,32,256); computeBarrier();
    BindCompute(cmd,mDistancePipeline,mPipeLayout,mSet,mCamera,64,512); computeBarrier();
    BindCompute(cmd,mBorderPipeline,mPipeLayout,mSet,mCamera,64,512); computeBarrier();
    BindCompute(cmd,mRelocatePipeline,mPipeLayout,mSet,mCamera,256,1); computeBarrier();
    BindCompute(cmd,mClassifyPipeline,mPipeLayout,mSet,mCamera,256,1); computeBarrier();
    mFastConverge=false;
}

void DDGIPass::ScrollTo(float x, float y, float z)
{
    // The physical atlas is toroidal: origins move only by complete probe cells.
    // A fast-converge frame rewrites every interior texel, which clears slots
    // that have just scrolled in without relying on a device-specific clear API.
    const float spacing=mConfig.origin_spacing0.w;
    const float nx=std::floor(x/spacing)*spacing, ny=std::floor(y/spacing)*spacing, nz=std::floor(z/spacing)*spacing;
    if(nx==mConfig.origin_spacing0.x && ny==mConfig.origin_spacing0.y && nz==mConfig.origin_spacing0.z) return;
    mConfig.origin_spacing0.x=nx; mConfig.origin_spacing0.y=ny; mConfig.origin_spacing0.z=nz;
    mConfig.origin_spacing1.x=nx; mConfig.origin_spacing1.y=ny; mConfig.origin_spacing1.z=nz;
    ++mConfig.probe_counts0.w; ++mConfig.probe_counts1.w; mFastConverge=true;
}

rh::engine::IImageView *DDGIPass::GetIrradianceView(uint32_t cascade){return mIrradianceView[cascade<2?cascade:0];} rh::engine::IImageView *DDGIPass::GetDistanceView(uint32_t cascade){return mDistanceView[cascade<2?cascade:0];}
}
