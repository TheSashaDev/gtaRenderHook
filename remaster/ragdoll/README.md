# SARagdoll — ядро active ragdoll для GTA: San Andreas 1.0 US

Это in-process 32-bit MSVC ASI-ядро. Физика отделена от GTA интерфейсом `IPhysicsBackend`; Jolt подключается только в `jolt_backend.hpp`. Заголовки требуют C++17. `tests/test_ragdoll.cpp` намеренно не включает Jolt и поэтому проверяется обычным 32/64-bit host compiler.

## Что уже сделано

* `include/saragdoll/ragdoll_def.hpp` — физически независимая модель из 13 частей: таз, грудь, голова, обе пары upper/fore arm, thigh/calf/foot. Идентификаторы SA сверены с [`source/game_sa/Enums/eBoneTag.h`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Enums/eBoneTag.h): root 0, pelvis 1, spine 2, spine1 3, neck 4, head 5, правая ветвь 21–26, левая 31–36, левая нога 41–44, правая 51–54.
* Размеры берутся из live-позиций костей в `ActivationPose`, а не из усреднённых размеров модели. Капсула ориентирована вдоль локальной Y; box и capsule получают диагональный тензор инерции. Массы используют Winter, Table 4.1: [PDF таблицы](https://www.kinovea.org/tools/references/2009%20-%20Winter%20-%20Table%204.1%20-%20Anthropometric%20data.pdf), исходная работа Dempster/Gaughran — [DOI](https://doi.org/10.1002/aja.1001200104). Табличные значения нормализуются после исключения кистей и плечевого сегмента, поэтому сумма ровно 1 для нашей выбранной модели; масса по умолчанию 75 kg.
* Суставы используют activation-relative frame. Hips/shoulders/neck/spine — swing-twist cone, knees/elbows — hinge. Пределы консервативны (hip ±~46°, shoulder до ~69°, knee 0…146°, elbow −135…6°) и должны калиброваться на анимациях. Dempster прямо описывает ball-and-socket и ограниченный knee/elbow диапазоны: [статья](https://doi.org/10.1111/j.1749-6632.1955.tb32112.x).
* `pd_control.hpp` — allocation-free shortest-path quaternion error, SPD torque с диагональным inertia, individual stiffness/damping/limit, global strength и безопасной обработкой нечисловых входов. Формула — Tan, Liu & Turk, 2011: [IEEE](https://doi.org/10.1109/mcg.2011.30), [PDF](https://faculty.cc.gatech.edu/~turk/my_papers/stable_pd.pdf).
* `backend.hpp` задаёт минимальный backend contract. `jolt_backend.hpp` использует реальные типы Jolt, а не псевдо-API.
* `col_converter.hpp` переводит COL compressed `int16` vertices + indexed triangles в кэшируемый независимый mesh. Сферы/boxes следует оставлять примитивами в backend; triangle path используется для COL mesh.

## Проверенные Jolt API

Источники проверены в pinned source commit/tag, файлы перечислены явно:

* `Jolt/Physics/Ragdoll/Ragdoll.h`: `RagdollSettings`, nested `RagdollSettings::Part` с `BodyCreationSettings` и `mToParent`, `mSkeleton`, `CreateRagdoll`, runtime `Ragdoll::AddToPhysicsSystem`, `SetPose`, `GetPose`, `DriveToPoseUsingMotors`.
* `Jolt/Skeleton/Skeleton.h`: `Skeleton::AddJoint`, `GetJointCount`, `GetJoint`, `CalculateParentJointIndices`, `AreJointsCorrectlyOrdered`.
* `Jolt/Physics/Constraints/SwingTwistConstraint.h`: `SwingTwistConstraintSettings`, `mSpace`, `mPosition1/2`, `mTwistAxis1/2`, `mPlaneAxis1/2`, cone/twist limits, `Create`, `SetTargetOrientationCS`, `SetTargetOrientationBS`, motor states.
* `Jolt/Physics/Constraints/HingeConstraint.h`: `HingeConstraintSettings`, `mPoint1/2`, `mHingeAxis1/2`, `mNormalAxis1/2`, `mLimitsMin/Max`; runtime `SetTargetAngle`, `SetTargetOrientationBS`, `SetMotorState`.
* `Jolt/Physics/Constraints/MotorSettings.h`: `EMotorState::{Off,Velocity,Position,PositionAndVelocity}`, `SetTorqueLimit`, `mSpringSettings`, and limits.
* `Jolt/Physics/PhysicsSystem.h`: `Init`, `GetBodyInterface`, `AddConstraint`, `RemoveConstraint`, `Update`, `SetGravity`.
* Object layers are not magic globals: define application `BroadPhaseLayerInterface`, `ObjectVsBroadPhaseLayerFilter`, and `ObjectLayerPairFilter`, then pass all three to `PhysicsSystem::Init(maxBodies, numMutexes, maxPairs, maxContacts, ...)`. The adapter maps `BackendBody::object_layer` to Jolt `ObjectLayer`; the standard moving/non-moving two-layer setup should be kept in the host because its lifetime must exceed `PhysicsSystem`.
* `Jolt/Physics/Body/BodyInterface.h`: `CreateAndAddBody`, `CreateConstraint`, `SetPositionAndRotation`, `GetPositionAndRotation`, `AddTorque`, `RemoveBody`, `DestroyBody`.
* `Jolt/Physics/Collision/Shape/CapsuleShape.h`, `BoxShape.h`, `MeshShape.h`: settings constructors and `Create`; mesh takes `VertexList` + `IndexedTriangleList` and is static-only, an important limitation for SA world geometry.
* `Jolt/Physics/Body/BodyCreationSettings.h`: `mOverrideMassProperties = MassAndInertiaProvided`, `mMassPropertiesOverride.mMass`, `mMassPropertiesOverride.mInertia` (`Mat44`).

Jolt требует `Jolt/Jolt.h` перед остальными Jolt headers (см. `Build/README.md`). Адаптер принимает host-owned `TempAllocator` и `JobSystem` и вызывает `PhysicsSystem::Update`; ownership намеренно не скрывается.

### 32-bit Windows verdict

Jolt **официально поддерживает x86 Windows**: `Build/README.md` содержит отдельный раздел *MSVC CL – 32 bit* и скрипт `cmake_vs2026_cl_32bit.bat`, после которого собираются UnitTests/Samples. Для GTA нужно выбрать Win32 generator/toolset, не включать AVX2/AVX512 без runtime-проверки и отключить `TARGET_SAMPLES`, `TARGET_UNIT_TESTS`; `USE_SSE` можно оставить включённым для x86 SSE2, а `USE_AVX`, `USE_AVX2`, `USE_AVX512`, `USE_F16C`, `USE_LZCNT`, `USE_TZCNT`, `USE_FMADD` отключить для старых машин. CMake FetchContent в корневом `CMakeLists.txt` закреплён на `v5.2.0`; CI с интернетом скачает архив.

## Коллизия с миром SA

События надо собирать в ограниченном радиусе вокруг ragdoll (ориентир 35–50 m; обновление по смене сектора, а не каждый physics substep):

1. Через `CWorld::GetSectorX`, `GetSectorY` и `CWorld::GetSector`, затем списки building/object в каждом секторе отобрать entities whose bounding boxes overlap ragdoll bounds. `gta-reversed/source/game_sa/World.cpp` регистрирует `GetSector` по адресу **0x407260**, а примеры прохода секторов находятся в [`Entity.cpp`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Entity/Entity.cpp) и [`World.cpp`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/World.cpp).
2. У entity вызвать `CEntity::GetColModel()` (документировано в [`Entity.h`](https://gta-reversed.github.io/gta-reversed/Entity_8h_source.html)); модель кэшируется по `m_nModelIndex`/model id. Для самого SA collision broadphase полезен `CWorld::ProcessVerticalLine` и его sector walker, который вызывает `CCollision::ProcessColModel`/`ProcessVerticalLine` (см. [`World.cpp`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/World.cpp)).
3. COL spheres и boxes преобразуются в Jolt Sphere/Box или compound; COL triangle arrays и COL2+ compressed vertices проходят `convert_col_triangle_mesh`. Для каждой модели строится один static Jolt `MeshShape` (Jolt требует mesh static; динамические объекты лучше convex hull/compound). Перемещение entity не должно порождать новый mesh: менять transform тела.
4. Cache invalidation: удалить model cache при unload/замене collision model; не удерживать указатели на streamed `CColModel`. Лимит — например 128 моделей/8 MB, LRU; при выходе из streaming radius удалить Jolt bodies, но оставить небольшие CPU mesh entries только если model остаётся resident.

Оценка стоимости: построение BVH Jolt mesh — O(V+T) и обычно миллисекунды на крупную модель, поэтому строить вне physics step; broadphase insertion — O(log N) на entity. Внутри шага 13 динамических тел плюс только overlapped static bodies. Не добавляйте все ~10k building entities: это и есть известная причина просадок старых модов.

## Write-back и переходы

На каждом игровом кадре после чтения Jolt world transforms собрать matrix каждой части и вычислить object-space bone transforms относительно world matrix ped. До этого перехватывается `CEntity::UpdateRpHAnim` по адресу **0x532B20** — адрес подтверждён gta-reversed/MTASA wrapper ([пример вызова](https://github.com/multitheftauto/mtasa-blue/blob/master/Client/game_sa/CEntitySA.cpp)). Порядок:

1. вызвать оригинальный `UpdateRpHAnim`, чтобы hierarchy имела валидные skin matrices;
2. вычислить animation pose и ragdoll pose; slerp world bone transforms с весом `blend`, затем записать per-bone local matrices в `RpHAnimHierarchy`, вызвать `RpHAnimHierarchyUpdateMatrices`;
3. blend in/out экспоненциально за 100–250 ms, при `strength=0` не трогать animated hierarchy;
4. при выходе из ragdoll дождаться малой угловой/линейной скорости, зафиксировать root и выбрать get-up animation по chest facing (`dot(chest_forward, world_forward)` и `dot(..., world_right)` — front/back/left/right варианты). Сначала blend root и pelvis, затем конечности; проигрывать root-motion осторожно, иначе ped teleports.

`CEntity::GetBoneMatrix`, `CPed::GetBonePosition` (адрес `0x5E4280`) и `GetTransformedBonePosition` (адрес `0x5E01C0`) задокументированы в gta-reversed class references. Точные offsets приватного `RpHAnimHierarchy` конкретного RenderWare build остаются integration work: использовать существующие утилиты IK plugin, а не угадывать layout.

## Исследование старых SA ragdoll модов

* **Ragdoll Bullet Physics / madleg** — Bullet подключался из CLEO/ASI, ragdoll был системой отдельных rigid bodies, привязанных offset relations к ped bones, с проекцией динамических объектов в SA. Автор описывал object COL builder, dynamic-object listener, constraint damping, get-up threshold, compressed-vector conversion и отдельный high-rate update. Источник: [тред madleg](https://gtaforums.com/topic/856770-sawiptest-another-ragdoll-attempt-bullet-physics/), включая обсуждение collision builder и update-rate trembling ([страница 2](https://gtaforums.com/topic/856770-sawiptest-another-ragdoll-attempt-bullet-physics/page/2/), [страница 7](https://gtaforums.com/topic/856770-sawiptest-another-ragdoll-attempt-bullet-physics/page/7/)).
* Практические проблемы: зависимость от строго **1.0 US**, CLEO/ASI и конфликтов других модов; рассинхрон physics update и animation FPS давал дрожание; incomplete collision coverage (static/scripted objects, vehicles и Z placement); bodies были projection в отдельный Bullet world, поэтому передача импульса SA vehicles и native ped collision требовали hacks; тюнинг массы и shape margin скрывал tunnelling вместо единой интеграции. Эти проблемы видны в авторских сообщениях, а не являются утверждением о закрытом исходном коде.
* **Ragdoll Bullet Physics** — распространённая сборка на базе madleg/Bullet (описания указывают CLEO 4 и отдельные 1.0 US ограничения): [каталог мода](https://gamemodding.com/en/gta-san-andreas/others/68910-ragdoll-bullet-physics.html). Публичные страницы не дают полноценного исходного кода, поэтому внутренние joint constants не следует считать проверенными. Новое ядро устраняет главные причины: in-process backend, live-size, кеш COL по model id, явный update/write-back и SPD.

## Проверка и ограничения

Команда проверки:

```text
g++ -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror \
  -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined -Iinclude tests/test_ragdoll.cpp
```

Результат: `saragdoll tests: PASS`. Проверяются суммы масс, положительность тензоров capsule/box, нулевая ошибка activation frames, clamping, SPD 1/3 DOF и большая `dt` против explicit PD, strength fade, NaN/inf, synthetic COL mesh и cache.

Непроверенные в sandbox предположения: фактическая структура/версии COL2 в конкретном US executable; точные RpHAnim private offsets; выбор списка building/object links в текущем gta-reversed commit; runtime availability of Jolt x86 toolchain on CI. Они отмечены намеренно: GTA integration обязана подтвердить их на 1.0 US с ASI loader. Jolt headers/API проверены по исходным путям выше, но сам Jolt не компилировался здесь из-за отсутствия checkout/network; CI CMake FetchContent делает эту проверку.

### Jolt process lifecycle and FP state

Include `jolt_lifecycle.hpp` in the ASI host and call `initialize_jolt()` once
before constructing `PhysicsSystem`: `RegisterDefaultAllocator()`, allocate
`Factory::sInstance`, `RegisterTypes()`, then `VerifyJoltVersionID()`. Destroy
all backends, bodies, constraints, shapes and `PhysicsSystem` objects first;
then call `shutdown_jolt()`, which calls `UnregisterTypes()` and deletes the
factory. Jolt's `RegisterTypes`/version check is documented in its pinned
[`RegisterTypes.h`](https://github.com/jrouwe/JoltPhysics/blob/v5.2.0/Jolt/RegisterTypes.h).

The CMake configuration disables `FLOATING_POINT_EXCEPTIONS_ENABLED` for an
in-process ASI. Jolt's `FPFlushDenormals`/`FPControlWord` helpers are scoped
RAII changes to the current thread's MXCSR and restore it; the host must not
leave an unscoped `_controlfp`/MXCSR change around the game loop. If an
integration enables Jolt FP exceptions, wrap only the physics call in the
corresponding scoped helper and restore GTA's control word before returning.
The pinned Build configuration documents both the x86 MSVC target and the
optional instruction-set flags: [Build/README.md](https://github.com/jrouwe/JoltPhysics/blob/v5.2.0/Build/README.md).
