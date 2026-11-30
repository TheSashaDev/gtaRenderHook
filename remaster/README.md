# GTA San Andreas Remaster

Некоммерческий fan-проект для **легальной GTA San Andreas PC 1.0 US** (32-bit,
HOODLUM). Это не новая игра и не архив ресурсов Rockstar: релиз содержит код,
свои шейдеры/форматы и инструменты, а файлы установленной игры читает только на
компьютере игрока. Проект рассчитан на одиночную игру.

## Что это такое

Хук в 32-битном процессе SA перехватывает нужные точки RenderWare и передаёт
описание сцены/запросы через shared-memory task queue в отдельный 64-битный
процесс `gta_sa_render_driver.exe`. Драйвер использует Vulkan; upstream
`gtaRenderHook` описывает этот путь как незавершённый backend, поэтому наличие
исходников ещё не означает готовый универсальный релиз или гарантию FPS.
Оригинальный RenderWare-путь остаётся fallback там, где интеграция не завершена.
См. [upstream README](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/README.md).

Offline-инструменты (`sapipe`, `satools`, `satex`, `samesh`, `saseams`, `saanim`)
запускаются пользователем на его копии игры и пишут результат в отдельный
каталог. Они не записывают каталог игры и не включают входные Rockstar-файлы в
пакет.

## Пять опор проекта

1. **Освещение.** RT-путь содержит заготовки физически мотивированного неба,
   DDGI, RT/TAA; отдельная растровая ветка содержит CSM и clustered lighting.
   Это разные integration drops, а не обещание, что все проходы уже включены в
   одну сборку.
2. **Полигоны и швы.** `samesh` читает пользовательский DFF, делает
   детерминированное упрощение с блокировкой граничных вершин и атрибутных швов,
   meshlets и HLOD. `saseams` анализирует контакты объектов и земли, а `sahlod`
   пишет собственный HLOD. Результат нужно проверить на своих ассетах.
3. **Анимация.** `saik` — проверенное header-only two-bone IK/foot placement
   ядро; `samm` — motion matching и инерциализация; `remaster_anim.asi`
   объединяет MM, IK и opt-in реакции в один guarded hook. ASI остаётся
   source-verified, не in-game proven.
4. **Текстуры.** `satex` готовит DDS-наборы albedo/normal/ORM/HGT и manifest;
   streaming-менеджер держит mip floor и подгружает mip в отдельном IO-потоке,
   но renderer-side adapter ещё требуется.
5. **Оптимизация.** CPU entity culling (только render preparation), GPU
   frustum/HZB culling, HLOD, texture residency и telemetry/saperf дают
   измеримый каркас. Ни один README не обещает универсальный множитель FPS.

## Архитектура и границы

- **32-bit game hook:** ASI работает только с проверенным образом SA 1.0 US и
  ставит патч лишь после PE/marker/prologue guard. Animation hook —
  `CEntity::UpdateRpHAnim` (`0x532B20`), telemetry использует отдельный call-site
  `0x53E981`, culling — ped pre-render.
- **IPC:** upstream task queue/shared memory передаёт draw calls, ресурсы и
  frame data; указатели game process не становятся renderer-ключами.
- **64-bit Vulkan driver:** отдельный процесс владеет Vulkan resources, RT,
  raster fallback и GPU passes. Точная связка DDGI/TAA/raster/streaming требует
  применения соответствующих integration hunks и GPU validation.
- **ASI safety:** `remaster_anim.asi` и старый отдельный `remaster_ik.asi`
  нельзя ставить вместе: они патчат одни шесть байтов. Unified ASI сначала
  вызывает vanilla, затем MM (только PLAYER), IK (eligible peds), реакции и
  единожды пишет матрицы.
- **Offline data:** инструменты работают с `--game` и `--out`; исходная игра не
  изменяется. Собственные форматы (`SASC`, `SASEAM`, `SAHL`, manifest/SMMDB) не
  являются файлами Rockstar.

## Карта модулей

Статус означает состояние проверенного drop, а не обещание полной интеграции.

| Модуль | Что делает | Статус |
|---|---|---|
| `ik` | two-bone IK, стопы, таз, slope и spring smoothing | **built+tested**; ASI/runtime — **needs in-game test** |
| `mm` | 27D motion matching, AABB search, BVH/retarget, inertializer | **built+tested**; production retarget/database — **needs art**, MSVC/in-game — **needs CI/test** |
| `anim-asi` | единый MM+IK+reaction hook для SA 1.0 US | source/tests; **needs MSVC CI и in-game test**; SMMDB — **needs art/data** |
| `ragdoll` | 13-part active-ragdoll core, Jolt adapter contract, COL conversion | portable tests/API review; **needs Jolt/MSVC CI и in-game test** |
| `entity-culling` | conservative ped render culling, hysteresis, safety fail-open | portable tests; **needs MSVC и in-game test**; occlusion queue пока не подключена |
| `gpucull` | HZB, frustum/AABB, two-phase GPU reject, indirect commands/LOD | CPU reference + shader smoke; **needs SPIR-V/GPU/in-game integration** |
| `atmosphere` | transmittance/multiscatter/sky-view/aerial LUT, clouds | C++/lexical tests; **needs glslang/GPU/integration и art** |
| `gi` / DDGI | cascaded probe trace, relocation/classification, irradiance/distance | CPU tests/integration source; **needs MSVC, Vulkan validation и in-game test** |
| `raster-lighting` | CSM и clustered lights для raster renderer | math/tests/integration hunk; **needs merge, MSVC/Vulkan и in-game test** |
| `taa` | compute TAA resolve, jitter, history/disocclusion | C++ tests; shader and required RT hunk **need SPIR-V/renderer/GPU validation** |
| `streaming` | thread-safe DDS mip residency/request manager | unit tests/API; **needs renderer adapter, fence/descriptor/Vulkan test** |
| `telemetry` | fixed SPSC frame ring, timers, CSV, stutter metrics | C++ tests/source guard; **needs MSVC и in-game capture** |
| `tools/satools` | read-only IDE/IPL/COL/IMG inventory и scatter | implemented/read-only; **needs CI и user-copy run**; output — user-owned input dependent |
| `tools/satex` | PBR input validation, mip processing, DDS/manifest | implemented; **needs CI и art/quality review**; BC encoders are not production-quality by default |
| `tools/samesh` | DFF inspection, QEM/fast simplify, meshlets, HLOD | tests documented; **needs CI и art review**; output depends on user assets |
| `tools/saseams` | seam/floating/clipping analysis and own binary | implemented; **needs CI, renderer integration и art review** |
| `tools/sapipe` | staged scan/extract/textures/meshes/seams/scatter/manifest/package | implemented; **needs CI, real game-copy run и art review** |
| `tools/saanim` | IFP/BVH/DFF frame/HAnim parsing, retarget/export | tests/source checks; **needs CI, production art и legal review** |
| `sahlod` | offline HLOD from INST/IDE/IPL data; own `SAHL` | tests/source checks; binary IPL and game load — **needs in-game test** |
| `remix` | RTX Remix compatibility/prototype notes and profile | **prototype/documented**, not default integrated path |
| `ci` / `docs/perf` | Linux/MSVC orchestration, perf spec and acceptance gates | scripts/specs exist; **needs successful MSVC/GPU runs** |

## Legal и данные

- Проект некоммерческий, single-player. Не распространяются `gta_sa.exe`,
  IMG/DAT/IPL/IDE/COL/DFF/TXD, скрипты, аудио, извлечённые текстуры или карта.
- Пользователь должен владеть входными файлами и сам запускать pipeline на своей
  установке.
- Для mocap допустимы CMU (с attribution и без перепродажи database) и 100STYLE
  (CC BY 4.0, с attribution). **LaFAN1 и Mixamo в этот проект не входят и не
  должны shipping/бандлиться**; Bandai-Namco dataset в README отмечен только для
  non-commercial workflow с attribution.
- Лицензии GTA, RenderHook и сторонних зависимостей не заменяются лицензией
  этого fan-проекта. Не включайте чужие community assets без отдельной проверки.
