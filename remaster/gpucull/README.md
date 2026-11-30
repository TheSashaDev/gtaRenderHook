# GPU-driven culling для SA remaster

Модуль предназначен для Vulkan 1.2 fork `gtaRenderHook`. Он заменяет CPU-списки видимых объектов и отдельные draw calls на frustum/HZB culling и массив `VkDrawIndexedIndirectCommand`.

## Состав

* `include/gpucull_shared.h` — общая математика C++17/GLSL 460: Vulkan-плоскости Gribb–Hartmann, sphere/AABB, безопасная проекция около near plane, выбор HZB mip, консервативный 2x2 тест и детерминированный LOD.
* `shaders/hzb_build.comp` — `r32f` HZB хранит самую дальнюю глубину блока 2x2: `max` для standard-Z и `min` для reverse-Z. Размер назначения равен `(source+1)/2`, поэтому нечётные строки/столбцы не теряются.
* `shaders/cull_instances.comp` — две фазы: предыдущий HZB, затем повторная проверка reject-объектов по текущему HZB. Пишет per-bucket indirect commands, visible indices и counters.
* `src/cpu_reference.hpp` — CPU reference без Vulkan SDK.

В каждой shader-файловой шапке перечислены set/binding. Push constants меньше 128 байт.

## Проверка

```sh
./tests/run_tests.sh
./tests/compile_shaders.sh       # exit 77, если glslangValidator не установлен
```

Тесты компилируются с C++17, warnings-as-errors, ASan/UBSan. Они проверяют ABI 20-байтной indirect-команды и std430 offsets, сравнивают frustum с brute-force sample, строят CPU HZB на случайных сценах с нечётными разрешениями и near-plane crossing, проверяют ноль false negatives и тестируют смену камеры в двухфазном проходе.

## Ограничения

В доступном снимке ветки `remaster` отсутствуют запрошенные `MeshPool`, `BackendMeshData` и `RayTracingRenderer.cpp`; точки подключения описаны в `INTEGRATION.md` и требуют привязки к фактическому Vulkan backend. Локально нет Vulkan SDK/glslang, поэтому `tests/glsl_smoke.py` выполняет механическую проверку; CI с SDK должен запускать `tests/compile_shaders.sh`.
