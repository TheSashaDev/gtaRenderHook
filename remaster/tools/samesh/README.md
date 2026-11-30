# samesh

`samesh` — офлайновый конвейер для некоммерческого ремастера GTA San Andreas,
без поставки и чтения файлов Rockstar в репозитории. Используются только Python
3.12, NumPy и стандартная библиотека.

## Команды

```text
python -m samesh dff-info model.dff
python -m samesh dff2obj model.dff model.obj
python -m samesh simplify mesh.npz small.npz --triangles 10000
python -m samesh meshlets mesh.npz meshlets.npz
python -m samesh hlod instances.json world.sahl
```

`dff.py` разбирает RenderWare chunks, Geometry/Material/Texture, Bin Mesh PLG
и Night Vertex Colors. Порядок `RpTriangle` — `(vertex2, vertex1,
materialId, vertex3)`, поэтому он нормализуется в обычный индексный треугольник.
Нативные платформенные буферы намеренно пропускаются.

`simplify.py` реализует детерминированные квадрики Garland--Heckbert, блокирует
граничные вершины и атрибутные швы, проверяет переворот нормали. Для больших
бесбюджетных батчей (более 5000 треугольников) используется bounded-memory
детерминированная выборка исходных граней; это сохраняет winding/швы и точный
лимит граней, но не является заменой QEM там, где требуется численная ошибка
поверхности. `target_error` всегда принудительно выбирает полный QEM-путь.

`meshlet.py` использует лимиты 64 вершины / 124 треугольника, строит sphere и
normal cone. `hlod.py` группирует инстансы по сетке, применяет кватернион,
создаёт уровни и пишет бинарный little-endian формат `SAHL`. Материалы пока
остаются per-material batches; интерфейс atlas baker можно подключить отдельно.

Проверка:

```text
PYTHONPATH=. python -m unittest discover -v
```

Источники форматов указаны в docstring каждого модуля:
GTAMods `RenderWare_binary_stream_file`, `RpGeometry`, `Bin_Mesh_PLG_(RW_Section)`
и `RpMaterial`; алгоритм квадрик — Garland & Heckbert (1997), meshlet limits и
bounds — официальный README meshoptimizer.

## Проверенные флаги RpGeometry

Сверка выполнена с первоисточником GTAMods:
https://gtamods.com/wiki/RpGeometry

- `TRISTRIP = 0x00000001`
- `POSITIONS = 0x00000002`
- `TEXTURED = 0x00000004`
- `PRELIT = 0x00000008`
- `NORMALS = 0x00000010`
- `LIGHT = 0x00000020`
- `MODULATEMATERIALCOLOR = 0x00000040`
- `TEXTURED2 = 0x00000080`
- `NATIVE = 0x01000000`

Число UV-наборов берётся из байта `((format >> 16) & 0xFF)`. Если он равен
нулю, используется совместимый fallback: `TEXTURED` означает один набор,
`TEXTURED2` — два. Поверхностные свойства читаются только для library version
`< 0x34000`. Нативная геометрия (`NATIVE`) явно отклоняется: её
платформенный буфер нельзя безопасно интерпретировать как обычную PC Geometry.
Треугольник Geometry имеет порядок `(vertex2, vertex1, materialId, vertex3)`.
Bin Mesh PLG описан здесь:
https://gtamods.com/wiki/Bin_Mesh_PLG_(RW_Section).

QEM является режимом по умолчанию для всех размеров. Только `simplify --fast`
включает более быстрый и менее качественный стабильный face-decimation. Флаг
`target_error` можно задавать без `target_triangles`: QEM будет делать коллапсы,
пока следующая квадратичная ошибка не превысит бюджет. Опции `meshoptimizer`/`gltfpack` намеренно отсутствуют: в этой версии нет
интеграции с их API и нет ложного fallback-флага.

## Native QEM backend

The package includes a dependency-free C++17 Garland--Heckbert implementation in
`samesh/native`. Build it with `g++ -O2 -std=c++17 -fPIC -shared` (or configure
`samesh/native` with CMake 3.21+). On Windows, CMake supports both Win32 and x64
and uses the static MSVC CRT. The optional loader first checks
`SAMESH_NATIVE_LIB`, then `samesh/_native/libsamesh_native.so` (or the matching
DLL/DYLIB name). A missing or unloadable library silently selects Python;
`from samesh import native` exposes `native.available()` and `native.reason()`.

`simplify_mesh(..., backend='auto')` uses native when available. Select
`backend='native'` to require it or `backend='python'` for the reference path;
`SAMESH_BACKEND=python` is useful for CI. `fast=True` always remains the explicit
face sampler and never selects native. Native and Python use double-precision
quadrics, deterministic edge keys, conservative boundary locking, rounded
position/UV/normal seam checks, local foldover/normal checks, and exact target
semantics.
