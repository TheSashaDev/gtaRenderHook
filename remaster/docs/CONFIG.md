# Конфигурация

Ниже перечислены все ключи, найденные в INI parser calls (`GetPrivateProfile*`),
INI templates и renderer/package config, плюс явно отделены API/config-block поля,
которые **не являются INI**. Boolean принимает `1/0`, `true/false`, `yes/no`, если
его читает animation ASI; отсутствующий или невалидный float возвращает fallback.

## `remaster_anim.ini` (unified animation ASI)

ASI ищет файл рядом с самим ASI. Для `[ik]` он предпочитает соседний
`remaster_ik.ini`, если тот существует; остальные секции читаются из
`remaster_anim.ini`.

| Section/key | Default | Значение |
|---|---:|---|
| `[anim] debug_log` | `0` | подробный animation log; базовые hook/ABI/database сообщения всё равно разрешены |
| `[mm] enable` | `1` | включить MM для PLAYER |
| `[mm] database` | `remaster_mm.smmdb` | имя/путь SMMDB; относительный путь считается от каталога ASI |
| `[mm] search_period` | `6` | период поиска/контроллера |
| `[mm] inertializer_halflife` | `0.12` | half-life inertializer |
| `[mm] trajectory_halflife` | `0.18` | half-life trajectory spring |
| `[ik] enable` | `1` | включить foot IK; отключает только IK, hook остаётся |
| `[ik] max_distance` | `65.0` | максимальная дистанция IK до камеры |
| `[ik] ray_rate_hz` | `30.0` | частота обновления кэша лучей |
| `[ik] ray_start` | `0.45` | старт вертикального луча над лодыжкой |
| `[ik] ray_length` | `1.50` | длина вниз; endpoint вычисляется из world Z |
| `[ik] max_step_up` | `0.45` | ограничение шага вверх |
| `[ik] max_step_down` | `0.45` | ограничение шага вниз |
| `[ik] max_pelvis_drop` | `0.40` | максимум опускания таза |
| `[ik] max_pelvis_raise` | `0.05` | максимум подъёма таза |
| `[ik] max_foot_tilt_deg` | `35.0` | максимум наклона стопы в градусах (в runtime переводится в радианы) |
| `[ik] ankle_height` | `0.09` | высота анимационной лодыжки над уровнем земли |
| `[ik] foot_halflife` | `0.05` | сглаживание стопы |
| `[ik] pelvis_halflife` | `0.08` | сглаживание таза |
| `[ik] tilt_halflife` | `0.06` | сглаживание наклона |
| `[reactions] look_at_enable` | `0` | opt-in look-at |
| `wall_brace_enable` | `0` | opt-in упор руками в wall/object |
| `slope_lean_enable` | `0` | opt-in наклон корпуса на склоне |
| `stair_pelvis_enable` | `0` | opt-in stair/pelvis damping |
| `flinch_enable` | `0` | opt-in flinch по снижению health |
| `weather_gait_enable` | `0` | opt-in weather/surface gait |
| `look_at_strength` | `1.0` | сила look-at |
| `wall_brace_strength` | `1.0` | сила wall brace |
| `slope_lean_strength` | `1.0` | сила slope lean |
| `stair_pelvis_strength` | `1.0` | сила stair damping |
| `flinch_strength` | `1.0` | сила flinch |
| `weather_gait_strength` | `1.0` | сила weather gait |
| `wall_ray_budget` | `8` | общий лимит горизонтальных wall rays за игровой кадр |
| `wall_ray_rate_hz` | `30.0` | частота wall-ray cache |
| `wall_ray_length` | `0.80` | длина wall ray |
| `wall_max_distance` | `30.0` | максимум дистанции wall trace; runtime ограничивает значением 30 |

Все reaction flags по умолчанию выключены, чтобы сохранять vanilla output.
`wall-brace` трассирует только buildings/objects через LOS; это не произвольная
коллизия.

## `entity-culling.ini`

Файл рядом с `entity-culling.asi`.

| Section/key | Source fallback | В template | Значение |
|---|---:|---:|---|
| `[culling] enable` | `true` | `true` | общий render-only kill switch |
| `occlusion_enable` | `false` | `false` | зарезервированный LOS path; current adapter queue не подключена, pending/unknown visible |
| `minimum_radius_m` | `15.0` | `15.0` | внутри радиуса culling запрещён |
| `hidden_frames` | `3` | `3` | сколько последовательных hidden samples нужно для cull |
| `ray_budget_per_frame` | `8` | `8` | bounded round-robin budget |
| `max_cache_age_frames` | `12` | `12` | возраст cache, после которого fail-open |
| `debug_log` | `false` | `false` | debug log/OutputDebugString counters, не overlay |

Здесь намеренно отмечено расхождение source fallback и example: копия example
явно выключает `occlusion_enable`, хотя parser fallback — false. Это не делает
LOS path рабочим.

## `telemetry.ini`

| Section/key | Default | Значение |
|---|---:|---|
| `[telemetry] enable` | `1` | включить ASI sampler |
| `window_seconds` | `10` | длительность окна CSV; runtime зажимает минимумом 1 |
| `csv_path` | `telemetry.csv` | базовый путь CSV; relative path — каталог игры |
| `stutter_factor` | `2.0` | порог stutter относительно rolling median |

Сессия создаёт `<csv_path>_NNNN.csv` и `<csv_path>_session_summary.csv`.
Telemetry измеряет CPU wall time; GPU timestamps этим ASI не заявлены.

## `[renderer]` templates

`packaging/default.ini` и `packaging/renderer.ini` содержат одинаковые ключи:

| Key | Default | Значение |
|---|---|---|
| `shader_directory` | `shaders` | каталог shader files относительно game root |
| `debug_log` | `false` | debug logging renderer/package |

В packaging имеется также:

| File/section/key | Default | Важно |
|---|---:|---|
| `anim.ini` / `[animation] enable` | `false` | template packaging key; текущий `remaster_anim.asi` его не читает, поэтому это не его runtime kill switch |

## Не INI: `EngineConfigBlock` (`rh_config.cfg`)

Эти поля сериализуются в JSON-файл `rh_config.cfg` под объектом `Engine`.
Это **не** ключи `[renderer]` и не INI. Файл читается из текущего каталога
процесса рендера; при обычном запуске игры это должен быть корень игры.
Первый запуск создаёт файл с defaults ниже. Значение `IsWindowed` равно
`gDebugEnabled`: в Release это `false`, в Debug — `true`.

| JSON key | Type | Default | Значение |
|---|---|---:|---|
| `IsWindowed` | bool | `false` Release / `true` Debug | окно рендера |
| `SharedMemorySizeMB` | uint32 | `32` | размер IPC shared memory |
| `RenderingAPI` | uint32 | `0` (DX11) | backend API id |
| `RendererWidth` / `RendererHeight` | uint32 | `1920` / `1080` | размер renderer |
| `RendererMode` | uint32 | `0` (`Auto`) | `0=Auto`, `1=RayTracing`, `2=Raster` |
| `TAAEnabled` | bool | `true` | temporal AA |
| `DDGIEnabled` | bool | `true` | DDGI global illumination |
| `SeamDecalsEnabled` | bool | `true` | seam decal pass |
| `PostFXEnabled` | bool | `true` | post-processing pass |
| `AutoExposureEnabled` | bool | `true` | automatic exposure |
| `BloomEnabled` | bool | `true` | bloom |
| `ColorGradingEnabled` | bool | `true` | LUT/color grading |
| `FilmEffectsEnabled` | bool | `false` | film effects |
| `ExposureCompensationEV` | float | `-1.5` | exposure offset |
| `ExposureAdaptationUp` / `ExposureAdaptationDown` | float | `1.5` / `3.0` | adaptation rates |
| `BloomIntensity` | float | `0.08` | bloom strength |
| `LUTStrength` | float | `1.0` | grading LUT strength |
| `Tonemapper` | uint32 | `0` | tonemapper id |
| `FilmGrain` / `Vignette` / `ChromaticAberration` | float | `0.0` / `0.0` / `0.0` | film effect amounts |
| `AtmosphereEnabled` | bool | `true` | atmosphere pass |
| `WetnessEnabled` | bool | `true` | wet-road/material wetness |
| `RasterLightingEnabled` | bool | `true` | raster clustered/CSM lighting |

The deserializer falls back to these defaults for optional fields that are
missing. The first six base fields (`IsWindowed`, shared memory, API, width,
height, and mode) are required in a hand-written file. Use the shipped preset
rather than deleting individual keys.

### Safe-mode preset

`remaster/rh_config.safe.json` is a documented recovery preset. Close the game,
back up the existing root-level `rh_config.cfg`, then copy the preset to the
game root as `rh_config.cfg` and start once. It forces `RendererMode=2`
(Raster) and sets every optional renderer feature to `false`, including
`TAAEnabled`, `DDGIEnabled`, `SeamDecalsEnabled`, `PostFXEnabled`,
`AutoExposureEnabled`, `BloomEnabled`, `ColorGradingEnabled`,
`FilmEffectsEnabled`, `AtmosphereEnabled`, `WetnessEnabled`, and
`RasterLightingEnabled`; numeric controls remain conservative defaults. Restore
your backup to return to normal rendering.

## Streaming and other C++ defaults

`streaming::Config` is constructor configuration, not a user file:
`device_local_heap_bytes=0`, `reserve_bytes=256 MiB`, `budget_bytes=0` (then
`70% * heap - reserve`), `upload_budget_bytes=32 MiB`, `resident_floor_mips=3`,
`feedback_latency_frames=2`, `upgrade_confirm_frames=2`, and
`downgrade_delay_frames=8`. DDGI README values (cascade 0/1, 256 rays/probe/frame,
hysteresis 0.97) belong to pass/shader config. Atmosphere, `gpucull`,
`raster-lighting`, `sahlod`, and offline tools do not expose additional INI
parser keys in this tree.

## Проверка имени и владельца

Не смешивайте:

- `remaster_anim.ini` vs `remaster_ik.ini`: второй — только compatibility source
  для `[ik]` unified ASI.
- `entity-culling.ini` vs `telemetry.ini`: это отдельные ASI.
- `Engine.TAAEnabled`/`Engine.DDGIEnabled` vs `[renderer]`: разные config
  mechanisms.

Источники: `anim-asi/README.md` и `src/dllmain.cpp`,
`entity-culling/src/dllmain.cpp`/`entity-culling.ini.example`,
`telemetry.ini`/`telemetry/src/dllmain.cpp`, packaging templates,
`streaming/include/tex_streaming.hpp`, TAA/DDGI `EngineConfigBlock`.
