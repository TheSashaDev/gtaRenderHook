# RTX Remix prototype track для GTA San Andreas

Статус: **экспериментальный ранний путь**, не готовый ремастер и не замена `gtaRenderHook`.
Этот трек пытается получить ранний path-traced кадр через RTX Remix Runtime, который перехватывает старый графический API. SA — игра 2004 года, но это не означает автоматическую совместимость: Remix рассчитан прежде всего на DX8/DX9 с fixed-function pipeline; в смешанных играх shader-зависимые части могут выглядеть неправильно или не появляться: Remix не реконструирует произвольный shader draw; он может остаться в исходном raster/pass-through пути или быть пропущен, тогда как fixed-function draw становится Remix-сценой ([официальное объяснение совместимости](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/introduction/intro-compatibility.html)).

## Что реально можно ожидать

**Работает как прототип:** в удачной конфигурации игра запускается через D3D8→D3D9 и x86 Bridge, Remix показывает path-traced сцену, а мир можно захватывать и размечать в Toolkit. ModDB сейчас помечает SA как `Playable`, но это означает «игра запускается и выдаёт валидную графику», а не «готово к прохождению без дефектов» ([таблица ModDB](https://www.moddb.com/games/grand-theft-auto-san-andreas)). Публичный проект [GTASA-Remix](https://github.com/Hemry81/GTASA-Remix) также является community-попыткой, MIT, и требует SA 1.0 и актуальных Bridge/Remix файлов.

**Не обещаем:** корректные шейдерные здания/машины/педы, скиннинг педов, carcols-цвета, UI/HUD, небо, воду, частицы, LOD/дальний мир и стабильность при езде по карте. Список не теоретический: автор SA Remix отмечает баги воды, бесцветные автомобили и пропавшую шкалу здоровья, а MixMods в обновлении 2025 пишет, что SA под Remix остался очень нестабильным и проект они не продолжают ([MixMods](https://www.mixmods.com.br/2023/05/sa-rtx-remix/), [SA Remix issue #189 про цвета машин](https://github.com/NVIDIAGameWorks/rtx-remix/issues/189)).

Также известна серьёзная проблема утечки памяти в Runtime после 0.5.4 при перемещении по миру; issue сообщает о росте Bridge до 8–8.5 GB на 16 GB системе и закрытую как дубликат запись указывает, что это наблюдалось и в 1.1.0 ([#826](https://github.com/NVIDIAGameWorks/rtx-remix/issues/826), [#889](https://github.com/NVIDIAGameWorks/rtx-remix/issues/889)). Для воспроизводимого прототипа фиксируйте версию Runtime, логи и время до роста памяти.

## Требования

* Windows 10+ и RTX-capable GPU; официальная минимальная таблица требует Windows 10 и любую RTX-карту, рекомендует GeForce RTX 4070+ и 12 GB VRAM ([технические требования NVIDIA](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/introduction/intro-requirements.html)). Это **не** гарантия FPS для SA.
* Собственная, законно приобретённая копия классического **GTA San Andreas 1.0 US (HOODLUM)**. Не скачивайте exe/архивы из этого трека; проект SA Remix прямо рекомендует downgrade до 1.0 для Remix ([его README](https://github.com/Hemry81/GTASA-Remix)).
* RTX Remix Runtime для **x86**. SA — 32-bit; официальная установка говорит выбрать `rtx-remix-for-x86-games`, в котором есть 32-bit `d3d9.dll`, `.trex/NvRemixBridge.exe` и 64-bit Renderer внутри `.trex` ([NVIDIA: установка Runtime](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/installation/install-runtime.html)).
* D3D8→D3D9 wrapper [crosire/d3d8to9](https://github.com/crosire/d3d8to9), BSD 2-Clause. NVIDIA документирует D3D8→D3D9 как отдельный wrapper-путь, а таблица ModDB SA прямо указывает d3d8to9 ([NVIDIA compatibility](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/introduction/intro-compatibility.html), [ModDB SA](https://www.moddb.com/games/grand-theft-auto-san-andreas)).
* ASI loader — например [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), MIT. Не кладите две DLL, претендующие на одно имя. Если `d3d8.dll` занят d3d8to9, используйте loader proxy для другой поддержанной библиотеки (например `vorbisFile.dll`) или Silent’s loader. Это согласуется с отчётом SA issue #92, где исправлением отсутствующего Alt+X оказался non-x64 Ultimate ASI Loader ([#92](https://github.com/NVIDIAGameWorks/rtx-remix/issues/92)).

### Дополнительные моды: только по одному и с резервной копией

Они **не входят** в deliverable и здесь не перераспределяются.

| Компонент | Зачем | Лицензия/оговорка |
|---|---|---|
| [SA Remix project](https://github.com/Hemry81/GTASA-Remix) | Скрипты/инструкции и community assets | MIT для репозитория; отдельные assets/зависимости могут иметь свои условия. Не считать его конфиг доказанно стабильным. |
| [RTX Remix / dxvk-remix](https://github.com/NVIDIAGameWorks/dxvk-remix) | Runtime/renderer и x86 Bridge components | zlib для open-source `dxvk-remix`; готовые Runtime binaries берите у NVIDIA, не копируйте их в этот трек ([metadata](https://api.github.com/repos/NVIDIAGameWorks/dxvk-remix)). |
| [Open Limit Adjuster](https://github.com/GTAmodding/III.VC.SA.LimitAdjuster) | Лимиты памяти/списков; может помочь большим наборам ассетов | MIT; не «лечит» несовместимые shader draw calls. |
| [SA-MixSets](https://github.com/JuniorDjjr/SA-MixSets) | Набор фиксируемых SA-твиков | MIT; включайте только нужные настройки и проверяйте конфликт с Runtime. |
| [SilentPatch](https://github.com/CookiePLMonster/SilentPatch) | Общие исправления 1.0/современной Windows | MIT; не является RTX-адаптером. |
| [SkyGfx](https://github.com/aap/skygfx) | Альтернативные RenderWare pipelines/графика | GitHub API не указывает лицензию (`license: null`), поэтому не считать разрешённым для перепаковки. В baseline Remix не ставить: его собственные pipeline/shader effects могут увеличивать число несовместимых draw calls. Для отдельного raster/Vulkan-трека SkyGfx полезен ([описание опций](https://gtamods.com/wiki/SkyGfx)). |
| Essentials Pack | Так его перечисляет SA Remix | Составной пакет: источник/условия отдельных компонентов нужно проверять у автора. GameBanana-страница пакета указывает CC BY-NC-ND 4.0; не перепаковывать ([GameBanana](https://gamebanana.com/mods/720159)). |

Для первого запуска лучше: **чистая 1.0 + wrapper + Runtime + один ASI loader**, без ENB, SkyGfx, RenderHook и других графических хуков.

## Пошаговая установка

1. Установите игру из своей легальной копии и сделайте отдельный backup каталога. Если версия не 1.0 US, примените проверенный downgrade из README SA Remix; проверяйте exe по хэшу/документации инструмента, а не по случайному архиву. Не заменяйте оригинальные файлы этим треком.
2. Установите ASI loader. Для 32-bit SA берите Win32 вариант Ultimate ASI Loader; при конфликте с `d3d8.dll` используйте другой proxy-имя loader или Silent’s loader. Сначала проверьте, что тестовый `.asi` загружается, затем удалите тест.
3. Скачайте официальный релиз [RTX Remix Runtime](https://github.com/NVIDIAGameWorks/rtx-remix/releases) или Toolkit runtime и выберите пакет `x86`. Скопируйте его содержимое рядом с `gta-sa.exe`: `d3d9.dll`, `.trex/` (включая `NvRemixBridge.exe`) и зависимости. Официальная схема каталогов приведена [здесь](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/installation/install-runtime.html).
4. Установите **d3d8to9** в каталог игры согласно его README. В результате SA вызывает D3D8, wrapper переводит вызовы в D3D9, а Remix перехватывает D3D9. Не смешивайте с другой D3D8/D3D9 proxy без понимания цепочки загрузки.
5. Скопируйте этот `rtx.conf` рядом с exe. Запустите игру. При рабочем Runtime сверху должен появиться “Welcome to RTX Remix…”, а `Alt+X` должен открыть меню ([проверка NVIDIA](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/installation/install-runtime.html)). Если меню отсутствует, сначала уберите конфликт DLL/ASI: SA issue #92 показывает, что loader был практическим решением для этого симптома.
6. В Remix Developer Settings откройте **Game Setup**. Сначала оставьте texture lists пустыми; зайдите в несколько сцен: улица, интерьер, HUD, небо, вода, пед, машина. Официальная вкладка позволяет размечать UI, sky, ignore, decals, terrain и water ([Game Setup](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/runtimeinterface/remix-runtimeinterface-gamesetup.html)).
7. Захват и категории: откройте меню `Alt+X`, включите/запустите capture согласно вашей версии Runtime, пройдите сцены без teleport/free-camera, затем в Toolkit/Developer Settings помечайте фактически найденные текстуры. Сохраните изменения из UI в `rtx.conf` рядом с runtime. Для каждого hash списка проверяйте сам draw call: **не копируйте hashes из чужого проекта**, потому что hash зависит от версии Runtime, wrapper, mip/texture upload и набора модов.
8. После каждого изменения сохраняйте `gta-sa_d3d9.log`, `NvRemixBridge.log`, версию Runtime, GPU/driver и шаг воспроизведения. Перемещение по карте — отдельный тест утечки памяти; не объявляйте трек playable после одной удачной загрузки.

## Почему нужны fixed-function проверки

Официальная документация описывает Remix как перехват стандартизованных mesh/texture данных fixed-function pipeline; в shader pipeline цвет/геометрия могут вычисляться только внутри произвольного shader, поэтому часть draw calls не восстанавливается ([compatibility](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/introduction/intro-compatibility.html)). SA всё же содержит RenderWare D3D9 vertex shader descriptors, shader callbacks и custom pipelines ([gta-reversed `rpworld.h`](https://gta-reversed.github.io/gta-reversed/rpworld_8h_source.html), [CustomBuildingDNPipeline](https://gta-reversed.github.io/gta-reversed/CustomBuildingDNPipeline_8h_source.html), [CustomCarEnvMapPipeline](https://gta-reversed.github.io/gta-reversed/CustomCarEnvMapPipeline_8h_source.html)). Поэтому “SA — старая DX8 игра” недостаточно для вывода “всё совместимо”. План адресных экспериментов и то, что они ломают, — в [COMPAT_ASI_PLAN.md](COMPAT_ASI_PLAN.md).

## Что именно визуально проверять

* **Мир/интерьеры:** path-traced direct/indirect light возможен, но потребуется много ручных texture/material replacements.
* **UI/HUD:** Remix умеет исключать UI из path tracing и накладывать полноценный UI view только после корректной категории; без захваченных hashes HUD может стать геометрией или исчезнуть ([Game Setup](https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/runtimeinterface/remix-runtimeinterface-gamesetup.html)).
* **Sky/water:** sky и water требуют отдельных категорий; у community SA остаются проблемы воды. Не добавляйте placeholder hash.
* **Педы/автомобили:** shader/skinning/custom material paths — зона риска; известен баг белых/неправильных car colors ([issue #189](https://github.com/NVIDIAGameWorks/rtx-remix/issues/189)); SA Remix рекомендует Ped Spec как workaround для skin bugs, но это не доказательство полного skin capture ([SA Remix README](https://github.com/Hemry81/GTASA-Remix), [MixMods](https://www.mixmods.com.br/2023/05/sa-rtx-remix/)).
* **Shadows/LOD:** исходная игра может не отправлять в кадре объекты вне frustum; это ухудшает BVH, indirect bounces и тени. Remix имеет experimental anti-culling, но он стоит CPU/VRAM и не заменяет draw calls игры ([Anti-Culling System](https://github.com/NVIDIAGameWorks/dxvk-remix/blob/main/documentation/AntiCullingSystem.md)).

## Источники и границы проверки

Проверены официальные docs/option reference, ModDB compatibility row, открытый SA Remix, RTX Remix issues #44/#92/#186/#189/#826/#889, gta-reversed/plugin-sdk и SkyGfx/OLA/MixSets/ASI-loader metadata. Discord-indexed discussion учитывалась только когда её содержание отражено в публичных issue/ModDB links. Прямой run-тест этого прототипа в этой deliverable не проводился; поэтому все оценки совместимости обозначены как community/experimental, а hashes намеренно не заполнены.
