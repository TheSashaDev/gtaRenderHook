# DDGI для GTA San Andreas (Vulkan KHR RT)

Модуль реализует irradiance fields по Majercik et al., *Dynamic Diffuse Global
Illumination with Ray-Traced Irradiance Fields* (JCGT 2019), с relocation и
classification из follow-up 2021. Это самостоятельная реализация; код NVIDIA
RTXGI не копировался и его лицензия здесь не используется.

## Настройки

* Cascade 0: `32 x 8 x 32`, шаг по умолчанию 3 м, camera-following scroll.
* Cascade 1: `32 x 8 x 32`, шаг 16 м, с blend band.
* Irradiance: octahedral 8x8 (6x6 interior + border); distance: 16x16
  (14x14 interior + border).
* По умолчанию 256 rays/probe/frame; для бюджетных GPU задайте 128 в
  `frame_info.y` и dispatch width.
* Hysteresis 0.97, после scroll один кадр fast-converge (0.0 history).
* Chebyshev visibility, normal/view weighting, relocation и inactive classification.
* Scroll должен сдвигать `origin_spacing0/1` на целые probe cells; float origin
  хранится в config UBO, поэтому CPU/GLSL арифметика воспроизводима.

## Оценка стоимости

Это планировочная оценка для 256 rays/probe (16,384 probes, 4.19M RT rays) при
одной bounce и двух compute atlas passes; измерить нужно на целевых сценах.

| GPU tier | ориентир DDGI | примечание |
|---|---:|---|
| RTX 3060 / RX 6700 XT | 3--6 ms | 128 rays предпочтительнее |
| RTX 4070 / RX 7800 XT | 1.5--3 ms | 256 rays обычно приемлемо |
| RTX 4080/4090 / RX 7900 XTX | 0.8--2 ms | зависит от BLAS/TLAS и occupancy |

Memory: sample image около 16 MiB (RGBA32F/R32F), два irradiance atlas около 8 MiB и
два distance atlas около 8 MiB, плюс relocation/classification.

## Известные ограничения

* В этом deliverable CPU tests запускаются; GPU compiler/driver здесь не обязателен.
  `ci-linux.sh` компилирует GLSL, если `glslangValidator` установлен.
* Point/street lights are not in the probe miss unless they are represented by
  the upstream sky/emission inputs; emissive triangles have closest-hit support.
  At night, a zero upstream sky/sun buffer produces zero direct probe radiance
  rather than inventing a day-light fallback.
* `ScrollTo` snaps origins to cells and fast-converges the rewritten slots; the
  classification image records the six production states and the sampler ignores
  Off/Sleeping probes. A production caller must call `ScrollTo` as the camera
  tracking window moves.
* Runtime wiring в `RayTracingRenderer` и deferred composition выполняется по
  `INTEGRATION.md`; upstream файлы намеренно не редактируются.

## Источники

* Majercik et al., *Dynamic Diffuse Global Illumination with Ray-Traced
  Irradiance Fields*, JCGT 8(2), 2019: https://jcgt.org/published/0008/02/01/.
* Majercik et al., *Scaling Probe-Based Real-Time Dynamic Global Illumination
  for Production*, JCGT 10(2), 2021 (описание relocation/classification,
  hysteresis/state machine и cascades): https://jcgt.org/published/0010/02/01/.
