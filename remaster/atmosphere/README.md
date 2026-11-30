# GTA SA Remaster — физическое небо и облака

Модуль заменяет пустой `RenderSkyPolys` на недорогое физически мотивированное небо: Rayleigh/Mie/озон, диск Солнца с limb darkening, LUT многократного рассеяния, слой высотного тумана и процедурные объёмные облака. Все единицы — метры; радиусы Земли по умолчанию `6360 km / 6460 km`, поэтому параметры можно безопасно масштабировать под координаты SA.

## Быстрый старт

```sh
cd atmosphere
tests/run_tests.sh
python3 tools/make_previews.py
```

`tests/run_tests.sh` включает `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror` и ASan/UBSan. При наличии Pillow появляются PNG в `previews/`; без Pillow остаются PPM. GLSL SDK намеренно не требуется для C++-тестов.

В `include/atmosphere_shared.h` находятся одинаковые функции для GLSL 450 и C++17. Для C++ определите `ATMOSPHERE_CPP`: shim реализует только нужные `vec2/vec3/vec4`, чтобы тестировалась именно формула, используемая шейдерами. C++-ветка не использует векторные swizzle-выражения.

## Буферы и качество

1. `atmosphere_transmittance.comp`: 256×64 RGBA16F.
2. `atmosphere_multiscatter.comp`: 32×32 RGBA16F.
3. `atmosphere_skyview.comp`: 192×108 RGBA16F.
4. `atmosphere_aerial.comp`: 32×32×32 RGBA16F (RGB inscatter, A transmittance).
5. `clouds_noise_base.comp`: 128³ R8; `clouds_noise_detail.comp`: 32³ R8.
6. `clouds_raymarch.frag`: четверть разрешения, 48 шагов, с blue-noise jitter и temporal seed; upscale/accumulation делает существующий history pass.

`AtmosphereUniforms` — минимальный мост timecycle: направление/яркость Солнца, художественный tint, цвет и плотность haze, высота fog, coverage/type/precipitation облаков. Los Santos использует тёплый `haze_color` с малой `haze_density`; San Fierro — холодный цвет и повышенную плотность/`fog_height`.

Солнце ниже горизонта не даёт отрицательного света: видимая часть диска и солнечная фаза зажимаются, но LUT остаются конечными. Экспозиция — линейная HDR: рекомендуемый старт `exposure 1.0`, затем tonemap `1-exp(-exposure*color)` (пример reference renderer).

## Лицензии и источники

Собственные уравнения написаны по опубликованным работам, код из сторонних репозиториев не копировался. Для возможного будущего заимствования проверены: [gtaRenderHook MIT](https://github.com/TheSashaDev/gtaRenderHook/blob/remaster/LICENSE), [Fewes/MinimalAtmosphere MIT (Felix Westin)](https://github.com/Fewes/MinimalAtmosphere/blob/master/LICENSE), [sebh/UnrealEngineSkyAtmosphere MIT (Epic Games)](https://github.com/sebh/UnrealEngineSkyAtmosphere/blob/master/LICENSE). Их лицензии требуют сохранить уведомление об авторстве при копировании. Теория: [Hillaire, EGSR 2020 PDF](https://sebh.github.io/publications/egsr2020.pdf), [Schneider, HZD clouds, SIGGRAPH 2015](https://www.guerrilla-games.com/read/the-real-time-volumetric-cloudscapes-of-horizon-zero-dawn), [Hillaire, Frostbite clouds 2016](https://www.ea.com/frostbite/news/the-realtime-volumetric-cloudscapes-of-horizon-zero-dawn).

`shaders/` содержит только thin entry points и bindings для Vulkan; shared header — самостоятельная реализация по этим источникам. GTA San Andreas и GTA RenderHook остаются отдельными лицензируемыми компонентами; этот мод — некоммерческий fan project.

## Validation note

`tests/run_tests.sh` runs the C++ sanitizer tests and `tests/glsl_smoke.py`. The latter invokes `glslangValidator -V --target-env vulkan1.2` when installed and otherwise performs only a lexical preflight; a successful local run without glslang is not a SPIR-V compile result.
