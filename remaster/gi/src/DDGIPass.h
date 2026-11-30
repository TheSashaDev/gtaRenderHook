#pragma once
#include "../include/ddgi_shared.h"
#include <Engine/Common/ScopedPtr.h>
#include <cstdint>
namespace rh::engine { class IBuffer; class IDescriptorSet; class IDescriptorSetAllocator; class IDescriptorSetLayout; class IDeviceState; class IImageBuffer; class IImageView; class IShader; class ISampler; class ICommandBuffer; class IPipelineLayout; class VulkanComputePipeline; class VulkanRayTracingPipeline; }
namespace rh::rw::engine {
class RTSceneDescription;
class CameraDescription;
struct DDGIInitParams { rh::engine::IDeviceState &Device; RTSceneDescription *mScene; CameraDescription *mCamera; rh::engine::IBuffer *mSkyCfg; uint32_t mWidth; uint32_t mHeight; };
class DDGIPass {
public:
    explicit DDGIPass(const DDGIInitParams &params);
    void Execute(void *tlas, rh::engine::ICommandBuffer *cmd_buffer);
    // Move both toroidal cascades by whole fine-grid cells. The next Execute
    // rewrites the scrolled-in slots with zero history.
    void ScrollTo(float x, float y, float z);
    rh::engine::IImageView *GetIrradianceView(uint32_t cascade = 0);
    rh::engine::IImageView *GetDistanceView(uint32_t cascade = 0);
    rh::engine::IImageView *GetClassificationView() { return mClassificationView; }
    rh::engine::IBuffer *GetConfigBuffer() { return mConfigBuffer; }
    bool WasScrollReset() const { return mFastConverge; }
private:
    rh::engine::IDeviceState &Device;
    RTSceneDescription *mScene;
    CameraDescription *mCamera;
    rh::engine::ScopedPointer<rh::engine::IDescriptorSetAllocator> mDescSetAlloc;
    rh::engine::ScopedPointer<rh::engine::IDescriptorSetLayout> mSetLayout;
    rh::engine::ScopedPointer<rh::engine::IDescriptorSet> mSet;
    rh::engine::ScopedPointer<rh::engine::IPipelineLayout> mPipeLayout;
    rh::engine::ScopedPointer<rh::engine::VulkanRayTracingPipeline> mTracePipeline;
    rh::engine::ScopedPointer<rh::engine::VulkanComputePipeline> mIrradiancePipeline;
    rh::engine::ScopedPointer<rh::engine::VulkanComputePipeline> mDistancePipeline;
    rh::engine::ScopedPointer<rh::engine::VulkanComputePipeline> mBorderPipeline;
    rh::engine::ScopedPointer<rh::engine::VulkanComputePipeline> mRelocatePipeline;
    rh::engine::ScopedPointer<rh::engine::VulkanComputePipeline> mClassifyPipeline;
    rh::engine::ScopedPointer<rh::engine::IShader> mTraceRayGen, mTraceMiss, mTraceHit, mTraceAnyHit;
    rh::engine::ScopedPointer<rh::engine::IShader> mIrradianceShader, mDistanceShader, mBorderShader, mRelocateShader, mClassifyShader;
    rh::engine::ScopedPointer<rh::engine::IBuffer> mShaderBindTable;
    rh::engine::ScopedPointer<rh::engine::IBuffer> mConfigBuffer;
    rh::engine::ScopedPointer<rh::engine::IImageBuffer> mSamples, mIrradiance[2], mDistance[2], mRelocation, mClassification;
    rh::engine::ScopedPointer<rh::engine::IImageView> mSamplesView, mIrradianceView[2], mDistanceView[2], mRelocationView, mClassificationView;
    rh::engine::ScopedPointer<rh::engine::ISampler> mSampler;
    DDGIConfigStd140 mConfig{};
    uint32_t mFrame = 0;
    bool mFastConverge = true;
    bool mImagesInitialized = false;
};
}
