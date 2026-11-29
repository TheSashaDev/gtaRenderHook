# `samm` — motion matching для GTA SA Remaster

`include/samm/samm.hpp` — header-only C++17 runtime без данных Rockstar и без
mocap-файлов. Координаты Z-up, кватернион `(x,y,z,w)` и `Vec3` совпадают с
`saik`. Реализация AABB-поиска написана заново по опубликованной идее
motion matching; код Holden не копируется. API намеренно не зависит от RenderWare.

## Файлы

* `samm.hpp` — Skeleton/Clip/Database, 27D-признаки, точный brute-force и exact
  AABB search, inertialization, trajectory springs, BVH parser и retarget map.
* `include/samm/sa_bones.hpp` — verified gta-reversed eBoneTag IDs for the SA ped.
* `tests/test_samm.cpp` — тесты поиска, тегов, фильтрации, spring,
  inertialization, NaN/dt, BVH и identity retarget.
* `tests/benchmark.cpp` — 100 000 кадров, сравнение двух поисков.

## API и модель данных

```cpp
#include "samm.hpp"
using namespace samm;
Database db;
db.Build(clips, featureConfig); // нормализация mean/std и построение AABB
SearchQuery q;
q.feature = MakeFeatureVector(signals, db.featureConfig);
q.filter.requiredTags = MotionTag::Run;
q.filter.skipFramesNearClipEnds = 10;
SearchResult choice = db.Search(q); // тот же frame и cost, что BruteForce(q)
```

`Skeleton` хранит `parents`, имена, SA bone IDs и rest local transforms. `Clip`
хранит FPS и `ClipFrame` с local rotations/translations, root/pelvis translation
и заранее извлечённым `FeatureSample`. `Database` конкатенирует кадры, сохраняет
`ClipRange`, tags и `wetGroundVariant`. Группы признаков: позиции левой/правой
стопы (character space), их скорости, hip velocity, три будущие позиции и три
будущих facing-вектора. `FeatureConfig` задаёт пять весов и mean/std по 33
компонентам. Значения `NaN`/infinity заменяются безопасными конечными значениями.

`Database::Search` — AABB tree над contiguous feature blocks. Нижняя граница
включает расстояние до AABB и current-frame bias; tag/wet/clip-end filters
проверяются до кандидата. При равенстве cost выбирается меньший индекс, поэтому
результат совпадает с `BruteForce` (это проверяется 32 000 случайными запросами).

`Inertializer::BeginTransition(old, next, velocities)` задаёт offsets old-next,
а `Update` интегрирует точный critically-damped spring по позициям и log
кватернионам. При `dt=0` результат C0 равен старой позе; переданные скорости
сохраняют C1. `TrajectoryController` сглаживает stick velocity/facing тем же
exact spring, обновляет character-space position и выдаёт три predicted samples.

## Подключение к SA

Интеграционная точка — после ванильного `CPed::SetMoveAnim`: снять текущую
локальную pose из 32 костей, вычислить стопы/hip/velocity и prediction,
сформировать `SearchQuery`, выбрать frame, затем передать выбранные local
rotations/translations через inertializer в существующий post-blend слой.
SA bone IDs находятся в `Skeleton::saBoneIds`; root/pelvis translation и root rotation остаются
отдельными полями. `saik` (IK/foot placement) можно применять после выбранной
pose.

Ванильными остаются move state и его переходы, root-motion policy, collision/
physics, vehicle/ragdoll, task system и network/gameplay decisions. Этот модуль
не меняет выбор состояния, не заменяет `CTask` и не встраивает Rockstar
анимационные данные. Root motion следует применять ровно один раз: либо из
выбранного database frame, либо из принятой vanilla policy, но не обоими путями.

## BVH → database

`BvhLoader::Load` читает текстовый `HIERARCHY`/`MOTION`, root и JOINT, offsets,
End Site, произвольный порядок translation/rotation channels (включая ZXY и
XYZ) и frame time. `BvhToClip` переносит offsets/local rotations/root
translation в `Clip`. `BuildRetargetMap` сопоставляет нормализованные имена,
а rest-pose local alignment переносит rotation в SA skeleton; для одинаковых
rest skeletons pose сохраняется. Production pipeline должен отдельно вычислить
FeatureSample, контакты, clip tags, mean/std и cache them in the database.
Mocap archives и meshes намеренно не являются частью репозитория.

## Лицензии и источники

* Этот runtime — собственная реализация; `saik` остаётся отдельным локальным
  MIT-компонентом с его copyright notice.
* Daniel Holden/orangeduck [Motion-Matching](https://github.com/orangeduck/Motion-Matching)
  помечен MIT; при заимствовании кода нужно сохранить MIT notice. Здесь
  использованы только общие опубликованные идеи AABB/feature search и spring,
  без копирования исходников. См. также [Code vs Data Driven
  Displacement](https://www.theorangeduck.com/page/code-vs-data-driven-displacement).
* [CMU Graphics Lab database](https://mocap.cs.cmu.edu/) разрешает research и
  commercial use, но запрещает перепродавать сам database (включая converted
  form); credit CMU/NSF требуется согласно их странице. Файлы не bundled.
* [100STYLE](https://ianxmason.github.io/100style/) — CC BY 4.0; при внешней
  упаковке сохранять attribution Ian Mason, Sebastian Starke, Taku Komura и
  citation [Zenodo](https://zenodo.org/records/8127870). Файлы не bundled.
* [Bandai Namco Research Motiondataset](https://github.com/BandaiNamcoResearchInc/Bandai-Namco-Research-Motiondataset)
  — CC BY-NC (вариант dataset-1 явно содержит license); допустим только для
  некоммерческой сборки и с attribution. Не класть в коммерческий дистрибутив.
* [LaFAN1](https://github.com/ubisoft/ubisoft-laforge-animation-dataset) —
  CC BY-NC-ND 4.0: не shipping source clip/data; использовать только в
  отдельном допустимом non-commercial workflow, не производить derivatives,
  нарушающие ND.
* Mixamo не shipping: условия Adobe/Mixamo требуют получить asset отдельно и
  не распространять его вместе с модом. В репозитории нет Mixamo data.

## Проверка

Из корня этого модуля (путь к `saik` — read-only dependency):

```sh
c++ -std=c++17 -I/home/user/work/remaster/ik/include -Iinclude \
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
  -fsanitize=address,undefined -D_GLIBCXX_ASSERTIONS \
  tests/test_samm.cpp -o /tmp/samm-tests && /tmp/samm-tests
c++ -O2 -std=c++17 -I/home/user/work/remaster/ik/include -Iinclude \
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
  -D_GLIBCXX_ASSERTIONS tests/benchmark.cpp -o /tmp/samm-bench && /tmp/samm-bench
```

На Linux/g++ 14.2 результат тестов: `samm tests: PASS`. Один benchmark run
(54 000 кадров, 100 запросов, smooth synthetic cycle, `-O2`) дал
`brute_us_per_search=5287.64`, `accelerated_us_per_search=270.467`; цифры зависят
от CPU и compiler. В randomized test accelerator и brute-force дали одинаковый
frame на 32 000 запросах.

## Ограничения и следующие шаги

AABB blocks contiguous, поэтому на высокоразмерных и некоррелированных признаках
он может проигрывать brute-force; нужен profiling на реальном SA database.
BVH parser не заменяет production validation (units, coordinate conventions,
Euler semantics, contacts). Перед интеграцией нужны pose extraction из SA,
real SA bone-name table, cache format, offline feature statistics, clip tagging,
root-motion contract и отдельная legal review каждой redistributable data pack.
