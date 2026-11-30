# Интеграция с gtaRenderHook

## Проверенные исходники

На ветке `remaster` проверены следующие реальные файлы:

* [`FrameState`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/data_desc/frame_info.h) содержит `MeshInstanceState` в кадре.
* [`DrawCallInfo` и `MeshInstanceState`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/data_desc/instances/mesh_instance.h) описывают `MeshId`, `DrawCallId`, `PipelineId`, `LodId`, `WorldTransform` и массив draw calls.
* [`MeshInstanceStateRecorder`](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/rw_rh_engine_lib/render_client/mesh_instance_state_recorder.h) накапливает draw calls и материалы до `Flush()`.

Запрошенные пути `MeshPool`, `BackendMeshData` и `rendering_loop/ray_tracing/RayTracingRenderer.cpp` не обнаружены в доступном снимке этой ветки (в корне есть только минимальный `remaster/ik`). Поэтому ниже — ABI/архитектурный план, а не утверждение о конкретных полях отсутствующих классов.

## Поток данных

1. CPU оставляет один стабильный `GpuInstance` на записанный статический mesh draw call: `boundsMin/boundsMax`, индекс mesh/draw metadata, bucket и transform-derived bounds. `DrawCallInfo::MeshId`, `DrawCallId` и `LodId` выбирают запись `GpuDrawMetadata`.
2. Одинаковые индексный/вершинный буферы и material/pipeline state группируются в draw bucket. Bucket — это диапазон команд `bucket * maxPerBucket ...`; его счётчик находится в `Counts[bucket]`.
3. `cull_instances.comp` пишет `VkDrawIndexedIndirectCommand` (ровно 20 байт) и индексы исходных instance в `Visible`. `firstInstance` — позиция в `Visible`, что позволяет vertex shader использовать `gl_DrawID`/`gl_InstanceIndex` и bindless material lookup.
4. Для каждого bucket вызывается `vkCmdDrawIndexedIndirectCount` на его диапазоне команд; count buffer — `Counts[bucket]`. Нужна отдельная capacity-проверка `maxPerBucket` до dispatch или overflow flag.

## Синхронизация и место в frame graph

* После depth prepass (или depth pyramid source pass) строятся mip-уровни HZB. Для каждой пары уровней нужен compute barrier `shader write -> shader read`; odd width/height не округляются вниз.
* Первая dispatch-фаза culling читает HZB предыдущего кадра и пишет reject flags/commands. После depth prepass текущего кадра и сборки нового HZB выполняется barrier, затем вторая dispatch-фаза читает только phase-1 rejects и re-tests их по новому HZB.
* Culling расположен после depth prepass и до shading/материальных pass. Индirect draw выполняется после barrier `compute shader write -> draw indirect` и `shader read` для `Visible`.

## Возможности Vulkan 1.2

Перед созданием pipeline/device path capability-check обязателен (система `VulkanGPUInfo`/`VulkanDeviceState` добавляется другим инженером):

* `drawIndirectCount` для `vkCmdDrawIndexedIndirectCount` (`VK_KHR_draw_indirect_count` на старых устройствах);
* `shaderDrawParameters` для `gl_DrawID`/`gl_BaseInstance`;
* descriptor indexing (`VK_EXT_descriptor_indexing`, либо core Vulkan 1.2 feature bits) для bindless textures/materials;
* storage-buffer atomics, compute shader и достаточный `maxComputeWorkGroupInvocations` (shader использует 64).

Отсутствие любой обязательной capability должно выбирать CPU/обычный indirect fallback, а не silently включать этот pipeline.

## Оценка стоимости (RTX 3060, 1920x1080)

Это оценка, не измерение: при depth/HZB 1080p и 100k AABB instances в два compute dispatch по 64 threads получается около 1,563 workgroups на фазу, то есть 200k bounds tests, несколько SSBO reads и 4 HZB samples на прошедший frustum test. Ожидаемый порядок — примерно 0.1–0.4 ms GPU для HZB + cull при простой памяти и компактных bounds; bandwidth HZB около 9 MB на полный `r32f` pyramid (ceil-пирамида), а 100k instances — 4.8 MB `GpuInstance`. Реальное число зависит от occupancy, descriptor/cache hit rate, числа bucket и overdraw; это нельзя подтвердить без Vulkan SDK/железа и захвата GPU timestamps.
