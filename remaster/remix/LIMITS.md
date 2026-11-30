# RTX Remix prototype vs `gtaRenderHook` Vulkan RT

## Короткий вывод

Выбирайте **RTX Remix**, если нужен быстрый proof-of-concept path tracing поверх оригинального draw stream, вы готовы к 1.0 US, wrapper/Bridge, ручной категоризации hashes и несовместимым shader paths. Выбирайте **`gtaRenderHook` Vulkan RT**, если нужен играемый renderer с контролируемыми culling/LOD/skinning/material/light passes и вы готовы поддерживать собственный reverse-engineered hook. Эти треки не взаимозаменяемы и не должны грузиться одновременно.

## Сравнение

| Область | RTX Remix track | `gtaRenderHook` Vulkan RT |
|---|---|---|
| Точка интеграции | Перехват D3D9; для SA нужен D3D8→D3D9 wrapper. 32-bit SA требует x86 Bridge (`d3d9.dll` client → `.trex/NvRemixBridge.exe` → 64-bit renderer), схема подтверждена [NVIDIA install docs](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/installation/install-runtime.html). | Полный replacement/redirect RenderWare rendering в modern pipeline; архитектура проекта описана как hook в SA RenderWare с deferred shading, cascaded shadows, AO и SSR ([публичный обзор gtaRenderHook](https://deepwiki.com/petrgeorgievsky/gtaRenderHook/3.3-gta-san-andreas-hook)). |
| Данные сцены | Только то, что игра реально отправила через перехватываемый fixed-function-compatible draw. Shader draws могут быть пропущены/неправильны; официальная документация прямо предупреждает об этом ([compatibility](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/introduction/intro-compatibility.html)). | Можно забрать геометрию/материалы/скелет на уровне SA и построить свои draw lists, поэтому можно проектировать поддержку peds/vehicles/LOD вместо ожидания, что Remix реконструирует произвольный shader. Это преимущество архитектуры, не утверждение, что все функции уже реализованы в данном deliverable. |
| Assets | Toolkit/USD capture, texture hash lists, material replacement; огромный ручной контентный труд. UI/sky/decals/terrain/water надо категоризировать ([Game Setup](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/runtimeinterface/remix-runtimeinterface-gamesetup.html)). | Свой asset/material pipeline и формат replacement; нет Remix hash-category workflow, зато надо самим реализовать import/PBR/streaming и совместимость с модами. |
| Culling/BVH | Original SA culling может не отправлять объекты, нужные для RT shadows/bounces; Remix anti-culling сохраняет прошлые instances, но имеет CPU/VRAM cost и не создаёт отсутствующие draw calls ([Anti-Culling](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/documentation/AntiCullingSystem.md)). | Culling/Lod/shadow frusta можно контролировать в одном renderer; цена — собственная логика, память и риск отличий от vanilla gameplay. Публичный обзор прямо перечисляет frustum/LOD/shadow-frustum responsibilities ([gtaRenderHook overview](https://deepwiki.com/petrgeorgievsky/gtaRenderHook/3.3-gta-san-andreas-hook)). |
| Peds/vehicles | Наиболее рискованные сущности: SA skinning/custom pipeline и car material color state; SA issue #189 документирует белые кузова/неправильные цвета, community SA Remix упоминает skin workaround, воду и бесцветные машины ([#189](https://github.com/NVIDIAGameWorks/rtx-remix/issues/189), [MixMods](https://www.mixmods.com.br/2023/05/sa-rtx-remix/)). | Можно целенаправленно реализовать CPU/GPU skinning, deformation, carcols/remaps, vehicle lights и LOD. Это больше инженерии, но меньше зависимости от того, как draw call выглядел для D3D9 intercept. |
| UI/sky/water | Быстро получить baseline, но категории должны быть захвачены по hash; без этого UI может исчезнуть/попасть в world, sky/water требуют специальных типов. Community report всё ещё отмечает воду и HUD gaps ([Game Setup](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/runtimeinterface/remix-runtimeinterface-gamesetup.html), [SA Remix report](https://www.gtamodman.com/2023/07/gta-sa-rtx-remix-download-2023.html)). | Можно рендерить отдельными собственными passes и явно решать composition; нужно самому поддержать scale/UI coordinates/water simulation. |
| Стабильность | Прототипная. RTX Remix issue #826 сообщает memory leak после 0.5.4 при езде по миру; issue #889 говорит, что наблюдение сохранялось в 1.1.0 ([#826](https://github.com/NVIDIAGameWorks/rtx-remix/issues/826), [#889](https://github.com/NVIDIAGameWorks/rtx-remix/issues/889)). MixMods в 2025 советует не продолжать SA Remix из-за нестабильности ([MixMods](https://www.mixmods.com.br/2023/05/sa-rtx-remix/)). | Контроль утечек, lifecycle и профилирования находится у проекта; это не гарантия отсутствия bugs, но нет обязательного внешнего Bridge/Runtime memory path.
| Производительность | Path tracing добавляет BVH, rays и replacement assets; опубликованные замеры сообщали падение 1440p с ~842 FPS до ~48 FPS даже с DLSS Quality на RTX 4080 ([DSOGaming](https://www.dsogaming.com/pc-performance-analyses/grand-theft-auto-san-andreas-rtx-remix-path-tracing-50fps-nvidia-rtx4080/)). Эти цифры — чужой WIP measurement, не обещание для нашей сборки. | Можно выбирать raster/deferred/hybrid RT, resolution, culling и quality per pass; можно сделать playable preset, но нужно самостоятельно оптимизировать GPU/CPU и не обещать Remix-compatible captures.
| Установка/юридическая сторона | Игрок предоставляет свою SA 1.0 US. Runtime/wrapper/ASI берутся у авторов; мы не распространяем Rockstar files или third-party binaries. | Тоже требует собственной SA и modding permissions; собственный код может быть MIT/проектной лицензии, но ассеты/оригинальные файлы не становятся свободными.
| Контентный результат | Сильная сторона — быстро показать «что если»: path-traced light, USD capture, replacements. Слабая — визуальная целостность зависит от тысячи hashes и shader exceptions. | Сильная сторона — целостный renderer/gameplay baseline. Слабая — нужно написать почти всё, включая material authoring, compatibility layers, save/load and mod interactions.

## Решение для игрока

### Выберите Remix, если

* у вас RTX-capable GPU и интересует именно демонстрация path tracing;
* вы готовы использовать законную SA 1.0 US, D3D8→D3D9, x86 Bridge и ручной capture;
* вас устраивает WIP: частичный мир, дефекты педов/машин/UI/воды, возможные crashes и тестирование runtime version;
* вы готовы держать отдельную копию игры и отключать Remix при обычном прохождении.

### Выберите `gtaRenderHook`, если

* приоритет — стабильное прохождение и предсказуемые peds/vehicles/UI;
* важны собственные culling/LOD policies, skinning, lights и графические passes;
* вы готовы к более сложной установке/поддержке, но хотите единый renderer без Remix bridge/hash workflow;
* нужен playable graphics preset, а не capture-first proof-of-concept.

### Не делать

* Не ставить одновременно RTX Remix, `gtaRenderHook`, SkyGfx, ENB и несколько D3D proxy: такой стек невозможно диагностировать по одному логу.
* Не считать `rtx.conf` универсальным: generated option set меняется между Runtime builds. Проверяйте effective configuration и удаляйте опцию, которой нет в вашей версии ([RtxOptions](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/RtxOptions.md)).
* Не заполнять category hashes «примерными» значениями. Они должны появиться только из собственного capture/Alt+X workflow.
