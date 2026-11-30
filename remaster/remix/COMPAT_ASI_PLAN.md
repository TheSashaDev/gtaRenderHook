# COMPAT_ASI_PLAN.md — маленький ASI-помощник для SA 1.0 US

Это **план исследования**, а не готовый бинарник. Все адреса ниже относятся к классическому 32-bit SA 1.0 US (HOODLUM) и сверены по публичному `gta-reversed`/`plugin-sdk`; адреса для других exe применять нельзя. Исходный `plugin-sdk` разрешает использование/изменение по permissive license с сохранением уведомления ([LICENSE](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/LICENSE)).

## Общие правила

* На старте проверять PE timestamp/размер и известный hash exe; при несовпадении ASI должен отключиться.
* Не патчить exe на диске. Использовать trampoline/hook и восстанавливать исходное состояние при выгрузке, где это возможно.
* Делать переключатель `remixFriendly` и лог каждого изменения. Первым делом пробовать конфиг Remix (anti-culling/AABB), затем минимальный hook.
* Не включать одновременно SkyGfx/ENB/RenderHook: ASI должен диагностировать известные proxy DLL, но не пытаться «починить» чужой renderer.

## 1. Смягчить distance/frustum culling вокруг камеры

### Проверенные ссылки и адреса

* `CRenderer::SetupMapEntityVisibility(CEntity*, CBaseModelInfo*, float, bool)` — **0x553F60**.
* `CRenderer::SetupEntityVisibility(CEntity*, float&)` — **0x554230**.
* `CRenderer::SetupBigBuildingVisibility(CEntity*, float&)` — **0x554650**.
* `CRenderer::GetObjectsInFrustum(...)` — **0x554C60**.
* `CRenderer::AddEntityToRenderList(...)` — **0x5534B0**.
* `CRenderer::ScanWorld()` — **0x554FE0**; `ConstructRenderList()` — **0x5556E0**.
* Состояние: `ms_fFarClipPlane` **0xB76848**, `ms_vecCameraPosition` **0xB76870**, `ms_lodDistScale` **0x8CD800**, `ms_lowLodDistScale` **0x8CD804**; массивы visible/LOD перечислены в [Renderer.h](https://gta-reversed.github.io/gta-reversed/Renderer_8h_source.html).
* Перечисление результатов: `RENDERER_INVISIBLE=0`, `VISIBLE=1`, `CULLED=2`, `STREAMME=3` ([Renderer.h](https://gta-reversed.github.io/gta-reversed/Renderer_8h_source.html)). Полные function wrappers и адреса — [plugin-sdk CRenderer.cpp](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/plugin_sa/game_sa/CRenderer.cpp).

### Дизайн

1. В режиме Remix временно масштабировать `ms_lodDistScale`/`ms_lowLodDistScale` и, только для RT capture, поднять far clip с ограничением, чтобы не превратить каждый кадр в бесконечный список.
2. Если объекты всё ещё пропадают за камерой, перехватить `SetupEntityVisibility` и `SetupMapEntityVisibility`: вызвать оригинал для streaming/distance bookkeeping, затем переопределить только результат `CULLED` в `VISIBLE` для отобранных entity (near-camera/large buildings), сохранив `outDistance`.
3. Не возвращать `VISIBLE` безусловно для всех: это ломает streaming assumptions, даёт дубли LOD, CPU-spike и потенциальные crashes. Сравнивать кадр с `rtx.antiCulling.object.enable=True`, который уже умеет сохранять drawcall instances вне frustum ([официальная Anti-Culling документация](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/documentation/AntiCullingSystem.md)).

**Статус:** адреса verified; безопасная политика «что именно override» — **не проверена runtime-тестом**. Нельзя утверждать, что этот hook исправит описанный flicker без draw calls: Remix не может захватить геометрию, которую SA не отправила.

## 2. Принудительный fixed-function для building/vehicle/ped callbacks

### Buildings

`gta-reversed` даёт точные 1.0 US адреса custom day/night pipeline:

* `CCustomBuildingDNPipeline::ObjPipeline` — global **0xC02C1C**; `CUSTOM_BUILDING_DN_PIPELINE_ID` — developer pipeline id `0x98` ([header](https://raw.githubusercontent.com/gta-reversed/gta-reversed/master/source/game_sa/Pipelines/CustomBuilding/CustomBuildingDNPipeline.h)).
* `CreatePipe` **0x5D7100**, `CreateCustomObjPipe` **0x5D6750**, `CustomPipeAtomicSetup` **0x5D71C0**, `CustomPipeRenderCB` **0x5D6480**, `CustomPipeInstanceCB` **0x5D63E0**, `PreRenderUpdate` atomic **0x5D7200**, clump **0x5D72C0** ([implementation](https://raw.githubusercontent.com/gta-reversed/gta-reversed/master/source/game_sa/Pipelines/CustomBuilding/CustomBuildingDNPipeline.cpp)).
* Pipeline действительно переписывает pre-lit day/night colours (`NVCPipelineProcess` **0x5D6850**), а не просто хранит имя; его полное отключение изменит освещение времени суток.

Эксперимент: на входе `CustomPipeAtomicSetup` записывать исходный pipeline atomic, а для Remix-friendly profile назначать стандартный RenderWare D3D9 atomic pipeline. **Точная функция/адрес получения стандартного pipeline и безопасный эквивалент `RpAtomicSetPipeline` для всех типов atomic в публичном source не проверены** — этот пункт нельзя реализовать по одному адресу. Бросать `ObjPipeline`/ID без замены — плохая идея: это оставит geometry без корректного instance/render callback.

### Vehicles

* `CCustomCarEnvMapPipeline::ObjPipeline` — **0xC02D24**, pipeline id `0x9A`; material/atomic plugin offsets **0x8D12C4/0x8D12C8/0x8D12CC** ([gta-reversed header](https://raw.githubusercontent.com/gta-reversed/gta-reversed/master/source/game_sa/Pipelines/CustomCarEnvMap/CustomCarEnvMapPipeline.h)).
* `CustomPipeInstanceCB` **0x5D8490**, `PreRenderUpdate` **0x5D8870**, `CustomPipeRenderCB` **0x5D9900**, `CreatePipe` **0x5DA020**, `CustomPipeAtomicSetup` **0x5DA610** ([plugin-sdk implementation](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/plugin_sa/game_sa/CCustomCarEnvMapPipeline.cpp)).
* `CVehicleModelInfo::SetRenderPipelines()` **0x4C8900** и callback **0x4C88F4** ([plugin-sdk](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/plugin_sa/game_sa/CVehicleModelInfo.cpp)).

Эксперимент: логировать pipeline ID/atomic, затем для выбранных vehicles не назначать `CCustomCarEnvMapPipeline::ObjPipeline`, оставляя стандартный pipeline. **Непроверено**, какой стандартный callback/MatFX state безопасен при каждом типе (boat, heli, train, damage). Ожидаемые поломки: исчезнут env-map/chrome/specular effects, изменятся carcols/remap/alpha; issue Remix #189 уже показывает, что цвет материала SA не восстанавливается простым захватом ([#189](https://github.com/NVIDIAGameWorks/rtx-remix/issues/189)).

### Peds / skinning

* `CPed::Render()` — **0x5E7680** ([gta-reversed](https://gta-reversed.github.io/gta-reversed/classCPed.html)); plugin-sdk render-event call sites **0x5E77FC/0x5E780A** ([Events.h](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/shared/Events.h)).
* SA RenderWare skin API содержит `RpSkin`, weights и bone indices ([gta-reversed rpskin.h](https://gta-reversed.github.io/gta-reversed/rpskin_8h_source.html)); D3D9 vertex-shader descriptor содержит `numWeights`/`offsetBoneMatrices` ([rpworld.h](https://gta-reversed.github.io/gta-reversed/rpworld_8h_source.html)).

Не подменять ped callback на обычный rigid fixed-function без отдельной реализации CPU skinning: CJ/peds замрут в bind pose, растянутся или исчезнут. `CPed::Render` пригоден для диагностики/переключения, но точный SA callback, который всегда создаёт fixed-function indexed-blend draw, **не верифицирован**. Если тестировать `rtx.useVertexCapture=True`, это уже эксперимент Remix для простых shader paths, а не доказательство fixed-function ([Game Setup](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/runtimeinterface/remix-runtimeinterface-gamesetup.html)).

## 3. Отключить post effects и fog под Remix

Проверенные 1.0 US globals из plugin-sdk:

* `CPostEffects::m_bDisableAllPostEffect` — **0xC402CF**.
* `CPostEffects::m_bFog` — **0xC402C6**.
* Дополнительно: heat haze `m_bHeatHazeFX` **0xC402BA**, radiosity `m_bRadiosity` **0xC402CC**, grain `m_bGrainEnable` **0xC402B4**, color filter `m_bColorEnable` **0x8D518C**, rain `m_bRainEnable` **0xC402D1** ([plugin-sdk CPostEffects.cpp](https://raw.githubusercontent.com/DK22Pac/plugin-sdk/master/plugin_sa/game_sa/CPostEffects.cpp), [gta-reversed PostEffects](https://gta-reversed.github.io/gta-reversed/PostEffects_8h_source.html)).
* `CPostEffects::Fog()` — **0x704150**, `Render()` — **0x7046E0**.

Дизайн: после `CPostEffects::Update`/перед render каждый кадр, только если Remix profile активен, ставить `m_bDisableAllPostEffect=true` и `m_bFog=false`; сохранить предыдущие значения и вернуть их при выключении. Это убирает fullscreen filters и SA fog, но **не** создаёт физический volumetric fog в Remix. Точный безопасный hook-point порядка frame update не задан этим планом — **неверифицирован**; запись globals в неподходящий момент может быть перезаписана игрой.

Что ломается: night vision, heat haze, underwater ripple, grain, radiosity/color filters, cutscene/CCTV эффекты и исходная атмосферная дымка. Поэтому это profile для capture/debug, не default для игрока.

## 4. Стабилизировать LOD swaps

Проверенные адреса:

* `CRenderer::ResetLodRenderLists` **0x5536F0**, `AddToLodRenderList` **0x553710**, `AddToLodDontRenderList` **0x553740**, `ProcessLodRenderLists` **0x553770**.
* LOD list pointers: `ms_pLodDontRenderList` **0xB745CC**, `ms_pLodRenderList` **0xB745D0**, visible LOD arrays **0xB74830/0xB748F8**, counts **0xB76838/0xB76840**; full declarations — [Renderer.h](https://gta-reversed.github.io/gta-reversed/Renderer_8h_source.html).
* `CBaseModelInfo::m_fDrawDistance` присутствует в публичном model-info layout ([plugin-sdk CBaseModelInfo](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/CBaseModelInfo.h)); для конкретного `CLodAtomicModelInfo` адрес поля/верифицированный setter в этой задаче **не найден**.

Дизайн:

1. Не удалять LOD. В `SetupMapEntityVisibility` логировать entity/model/distance и добавить hysteresis: вход на high LOD при `d < enter`, возврат на low LOD при `d > exit`, где `exit > enter`.
2. Не менять `m_fDrawDistance` глобально без таблицы моделей: это вызовет скачки и загрузку огромного мира.
3. На frame boundary использовать `ProcessLodRenderLists` как диагностическую точку; не менять списки во время обхода.
4. Включить `rtx.enableAlwaysCalculateAABB=True` для более стабильного instance matching; upstream описывает AABB как средство улучшения tracking skinned/vertex-shaded calls ([RtxOptions](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/RtxOptions.md)).

**Статус:** адреса renderer hooks verified, hysteresis policy и Remix/SA visual result **неверифицированы**. Стабильность LOD обязана тестироваться на дорогах, больших зданиях, интерьерах и при развороте камеры.

## Ожидаемый порядок включения

1. Только log hooks (ничего не менять).
2. `rtx.antiCulling` + AABB.
3. Мягкое увеличение SA LOD scales.
4. Fog/post profile.
5. Отдельные building/car pipeline experiments.
6. Ped эксперимент последним; фиксировать bind pose, weights, draw count, crashes.

Не считать любой из этих hooks исправлением Remix: их цель — проверить гипотезы и собрать данные для собственного `gtaRenderHook`/будущего совместимого пути.
