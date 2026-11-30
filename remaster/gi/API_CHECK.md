# DDGIPass upstream API verification

All declarations below were fetched from `TheSashaDev/gtaRenderHook`, `refs/heads/remaster` (commit `648a90b0d705661cea0b48fab1fa303066a50d0f`). `FIXED` records a mismatch found during this pass and corrected in `src/DDGIPass.h/.cpp`.

| symbol | upstream file | quoted declaration | result |
|---|---|---|---|
| `Engine/Common/ScopedPtr.h` | `rh_engine_lib/Engine/Common/ScopedPtr.h` | `template <typename T> class ScopedPointer` | OK |
| `ScopedPointer::~ScopedPointer` | same | `~ScopedPointer() { delete mPtr; mPtr = nullptr; }` | OK: pass owns all `ScopedPointer` resources |
| `ScopedPointer::operator T*` | same | `operator T *() { return mPtr; }` | FIXED: public getters are non-const, matching non-const conversion |
| `IDeviceState` | `rh_engine_lib/Engine/Common/IDeviceState.h` | `class IDeviceState` | OK |
| `IDeviceState::CreateDescriptorSetLayout` | same | `IDescriptorSetLayout *CreateDescriptorSetLayout(const DescriptorSetLayoutCreateParams &params) = 0;` | OK via `DescriptorGenerator` |
| `IDeviceState::CreateDescriptorSetAllocator` | same | `IDescriptorSetAllocator *CreateDescriptorSetAllocator(const DescriptorSetAllocatorCreateParams &params) = 0;` | OK via `DescriptorGenerator` |
| `IDeviceState::CreatePipelineLayout` | same | `IPipelineLayout *CreatePipelineLayout(const PipelineLayoutCreateParams &params) = 0;` | OK |
| `IDeviceState::CreateShader` | same | `IShader *CreateShader(const ShaderDesc &params) override;` | OK |
| `IDeviceState::CreateBuffer` | same | `IBuffer *CreateBuffer(const BufferCreateInfo &params) override;` | OK |
| `IDeviceState::CreateImageView` | same | `virtual IImageView *CreateImageView(const ImageViewCreateInfo &params) override;` | OK |
| `IDeviceState::CreateSampler` | same | `virtual ISampler *CreateSampler(const SamplerDesc &params) override;` | OK |
| `IDeviceState::UpdateDescriptorSets` | same | `virtual void UpdateDescriptorSets(const DescriptorSetUpdateInfo &params) override;` | OK |
| `DescriptorGenerator` | `rw_rh_engine_lib/rendering_loop/DescriptorGenerator.h` | `class DescriptorGenerator` | OK |
| `DescriptorGenerator::DescriptorGenerator` | same | `DescriptorGenerator(rh::engine::IDeviceState &device);` | OK |
| `DescriptorGenerator::AddDescriptor` | same | `DescriptorGenerator &AddDescriptor(uint32_t set, uint32_t binding, uint32_t register_id, rh::engine::DescriptorType type, uint32_t count, uint32_t shader_stages, uint16_t flags = 0);` | OK |
| `DescriptorGenerator::FinalizeDescriptorSet` | same | `rh::engine::IDescriptorSetLayout *FinalizeDescriptorSet(uint32_t set, uint32_t max_count);` | OK |
| `DescriptorGenerator::FinalizeAllocator` | same | `rh::engine::IDescriptorSetAllocator *FinalizeAllocator();` | OK |
| `DescSetUpdateBatch` | `rw_rh_engine_lib/rendering_loop/DescriptorUpdater.h` | `class DescSetUpdateBatch` | OK |
| `DescSetUpdateBatch::Begin` | same | `[[nodiscard]] DescSetUpdateBatch &Begin(rh::engine::IDescriptorSet *set);` | OK |
| `DescSetUpdateBatch::UpdateImage` | same | `DescSetUpdateBatch &UpdateImage(uint32_t binding, rh::engine::DescriptorType type, rh::engine::ArrayProxy<rh::engine::ImageUpdateInfo> update_info, uint32_t array_start_idx = 0);` | OK |
| `DescSetUpdateBatch::UpdateBuffer` | same | `DescSetUpdateBatch &UpdateBuffer(uint32_t binding, rh::engine::DescriptorType type, rh::engine::ArrayProxy<rh::engine::BufferUpdateInfo> update_info, uint32_t array_start_idx = 0);` | OK |
| `DescSetUpdateBatch::End` | same | `DescSetUpdateBatch &End();` | OK |
| `DescriptorType::Sampler` | `rh_engine_lib/Engine/Common/types/descriptor_type.h` | `Sampler,` | OK |
| `DescriptorType::ROBuffer` | same | `ROBuffer,` | OK |
| `DescriptorType::StorageTexture` | same | `StorageTexture` | OK |
| `DescriptorType::RTAccelerationStruct` | same | `RTAccelerationStruct,` | OK |
| `ShaderStage::Compute` | `rh_engine_lib/Engine/Common/types/shader_stage.h` | `Compute = 1,` | OK |
| `ShaderStage::RayGen` | same | `RayGen = 64,` | OK |
| `ShaderStage::RayMiss` | same | `RayMiss = 128,` | OK |
| `ShaderStage::RayHit` | same | `RayHit = 256,` | OK |
| `ShaderStage::RayAnyHit` | same | `RayAnyHit = 512,` | OK |
| `ImageBufferFormat::RGBA16` | `rh_engine_lib/Engine/Common/types/image_buffer_format.h` | `RGBA16,` | OK |
| `ImageBufferFormat::R16` | same | `R16,` | OK |
| `ImageViewUsage::RWTexture` | `rh_engine_lib/Engine/Common/IImageView.h` | `RWTexture = 0b100,` | OK |
| `ImageLayout::Undefined` | `rh_engine_lib/Engine/Common/types/image_layout.h` | `Undefined,` | OK |
| `ImageLayout::General` | same | `General,` | OK |
| `ImageLayout::ShaderReadOnly` | same | `ShaderReadOnly,` | OK |
| `PipelineStage::Host` | `rh_engine_lib/Engine/Common/types/pipeline_stages.h` | `Host,` | OK |
| `PipelineStage::Transfer` | same | `Transfer,` | OK |
| `PipelineStage::RayTracing` | same | `RayTracing,` | OK |
| `PipelineStage::ComputeShader` | same | `ComputeShader,` | OK |
| `MemoryAccessFlags::MemoryWrite` | `rh_engine_lib/Engine/Common/types/memory_access_flags.h` | `MemoryWrite,` | OK |
| `MemoryAccessFlags::MemoryRead` | same | `MemoryRead,` | OK |
| `IDescriptorSetAllocator::AllocateDescriptorSets` | `rh_engine_lib/Engine/Common/IDescriptorSetAllocator.h` | `virtual std::vector<IDescriptorSet *> AllocateDescriptorSets(const DescriptorSetsAllocateParams &) = 0;` | OK; `DDGIPass` owns returned set |
| `IDescriptorSet` | `rh_engine_lib/Engine/Common/IDescriptorSet.h` | `class IDescriptorSet` | OK |
| `IDescriptorSetLayout` | `rh_engine_lib/Engine/Common/IDescriptorSetLayout.h` | `class IDescriptorSetLayout` | OK |
| `IPipelineLayout` | `rh_engine_lib/Engine/Common/IPipelineLayout.h` | `class IPipelineLayout` | OK |
| `IImageBuffer` | `rh_engine_lib/Engine/Common/IImageBuffer.h` | `class IImageBuffer` | OK |
| `IImageView` | `rh_engine_lib/Engine/Common/IImageView.h` | `class IImageView` | OK |
| `IBuffer::Update` | `rh_engine_lib/Engine/Common/IBuffer.h` | `virtual void Update(const void *data, uint32_t size) = 0;` | OK |
| `IBuffer::Lock/Unlock` | same | `virtual void *Lock() = 0;` / `virtual void Unlock() = 0;` | OK |
| `VulkanDeviceState::CreateRayTracingPipeline` | `rh_engine_lib/Engine/VulkanImpl/VulkanDeviceState.h` | `VulkanRayTracingPipeline *CreateRayTracingPipeline(const RayTracingPipelineCreateInfo &params);` | OK |
| `VulkanDeviceState::CreateComputePipeline` | same | `VulkanComputePipeline *CreateComputePipeline(const ComputePipelineCreateParams &params);` | OK; corrected to VulkanDeviceState factory |
| `VulkanRayTracingPipeline::GetShaderBindingTable` | `rh_engine_lib/Engine/VulkanImpl/VulkanRayTracingPipeline.h` | `std::vector<uint8_t> GetShaderBindingTable();` | OK |
| `VulkanRayTracingPipeline::GetSBTHandleSize` | same | `uint32_t GetSBTHandleSize();` | OK |
| `VulkanRayTracingPipeline::GetSBTHandleSizeUnalign` | same | `uint32_t GetSBTHandleSizeUnalign() const;` | OK |
| `VulkanCommandBuffer::BindRayTracingPipeline` | `rh_engine_lib/Engine/VulkanImpl/VulkanCommandBuffer.h` | `void BindRayTracingPipeline(VulkanRayTracingPipeline *pipeline);` | OK |
| `VulkanCommandBuffer::BindComputePipeline` | same | `void BindComputePipeline(VulkanComputePipeline *pipeline);` | OK |
| `VulkanCommandBuffer::DispatchRays` | same | `void DispatchRays(const VulkanRayDispatch &dispatch);` | OK; all required fields populated |
| `VulkanCommandBuffer::DispatchCompute` | same | `void DispatchCompute(const VulkanComputeDispatch &dispatch);` | OK |
| `VulkanCommandBuffer::PipelineBarrier` | `rh_engine_lib/Engine/Common/ICommandBuffer.h` | `virtual void PipelineBarrier(const PipelineBarrierInfo &info) = 0;` | OK |
| `VulkanRayDispatch` | `rh_engine_lib/Engine/VulkanImpl/VulkanCommandBuffer.h` | `IBuffer *mRayGenBuffer; ... uint32_t mX; uint32_t mY; uint32_t mZ;` | OK |
| `RayTracingGroup` | `rh_engine_lib/Engine/VulkanImpl/VulkanRayTracingPipeline.h` | `struct RayTracingGroup { RTShaderGroupType mType; uint32_t mGeneralId = ~0u; ... };` | OK |
| `RTShaderGroupType::General` | same | `General,` | OK |
| `RTShaderGroupType::TriangleHitGroup` | same | `TriangleHitGroup,` | OK |
| `RTSceneDescription::DescLayout` | `rw_rh_engine_lib/rendering_loop/ray_tracing/RTSceneDescription.h` | `rh::engine::IDescriptorSetLayout *DescLayout();` | OK |
| `RTSceneDescription::DescSet` | same | `rh::engine::IDescriptorSet *DescSet();` | OK |
| `CameraDescription::GetSetLayout` | `rw_rh_engine_lib/rendering_loop/ray_tracing/CameraDescription.h` | `rh::engine::IDescriptorSetLayout *GetSetLayout()` | OK |
| `CameraDescription::GetDescSet` | same | `rh::engine::IDescriptorSet *GetDescSet()` | OK |
| `Create2DRenderTargetBuffer` | `rw_rh_engine_lib/rendering_loop/ray_tracing/utils.h` | `rh::engine::IImageBuffer *Create2DRenderTargetBuffer(rh::engine::IDeviceState &, uint32_t w, uint32_t h, rh::engine::ImageBufferFormat f, uint32_t usage = ...)` | OK |
| `GetLayoutTransformBarrier` | same | `rh::engine::ImageMemoryBarrierInfo GetLayoutTransformBarrier(rh::engine::IImageBuffer *, rh::engine::ImageLayout src, rh::engine::ImageLayout dst);` | OK |
| `ImageMemoryBarrierInfo` | `rh_engine_lib/Engine/Common/ICommandBuffer.h` | `struct ImageMemoryBarrierInfo { IImageBuffer *mImage{}; ImageLayout mSrcLayout{}; ImageLayout mDstLayout{}; ... };` | OK |
| `AccelStructUpdateInfo::mTLAS` | `rh_engine_lib/Engine/Common/IDeviceState.h` | `struct AccelStructUpdateInfo { void *mTLAS; };` | OK; local array avoids temporary lifetime |
| `RenderTextureBuffer` ownership precedent | `rw_rh_engine_lib/rendering_loop/render_texture_buffer.h` | `ScopedPointer<IImageBuffer> Image; ScopedPointer<IImageView> View;` | OK: pass owns created images/views |
| `RTSceneDescription`/`CameraDescription` ownership | respective headers | `RTSceneDescription *mScene;` / `CameraDescription *mCamera;` in existing passes | OK: borrowed pointers, not deleted |
| `mSkyCfg` ownership | `RTPrimaryRaysPass.h` | `rh::engine::IBuffer *GetSkyCfg() { return mSkyCfg; }` | OK: borrowed SkyCfg pointer, not deleted |
| `Engine/Common/IDeviceState.h` include | upstream path | `#include <Engine/Common/IDeviceState.h>` | OK |
| `Engine/VulkanImpl/VulkanCommandBuffer.h` include | upstream path | `#include "Engine/VulkanImpl/VulkanCommandBuffer.h"` | OK |
| `Engine/VulkanImpl/VulkanDeviceState.h` include | upstream path | `#include "Engine/VulkanImpl/VulkanDeviceState.h"` | OK |
| `rendering_loop/DescriptorGenerator.h` include | upstream path | `#include "rendering_loop/DescriptorGenerator.h"` | OK |
| `rendering_loop/DescriptorUpdater.h` include | upstream path | `#include "rendering_loop/DescriptorUpdater.h"` | OK |
| `rendering_loop/ray_tracing/CameraDescription.h` include | upstream path | `#include "rendering_loop/ray_tracing/CameraDescription.h"` | OK |
| `rendering_loop/ray_tracing/RTSceneDescription.h` include | upstream path | `#include "rendering_loop/ray_tracing/RTSceneDescription.h"` | OK |
| `rendering_loop/ray_tracing/utils.h` include | upstream path | `#include "rendering_loop/ray_tracing/utils.h"` | OK |

## Fixed-tree recheck additions

* `ScrollTo` is a DDGIPass-local method; it does not depend on an unverified
  engine API.
* Storage images use `ImageBufferFormat::RGBA32` / `R32` and shader qualifiers
  `rgba32f` / `r32f`, avoiding the optional extended-storage-image feature that
  the upstream Vulkan device initialization does not enable.
* Relocation is declared for `RayGen|Compute` because the raygen probe-position
  helper reads it; classification remains compute-only.
* `Execute` binds the same three descriptor sets as upstream RT passes for ray
  tracing, and the compute helper binds only the DDGI and camera sets because
  compute shaders do not access set 2.
