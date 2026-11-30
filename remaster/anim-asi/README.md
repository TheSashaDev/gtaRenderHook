# Единый ASI анимации GTA San Andreas 1.0 US

`remaster_anim.asi` объединяет motion matching для PLAYER и reviewed foot IK в
**одном** post-hook `CEntity::UpdateRpHAnim` (`0x532B20`). Отдельный
`remaster_ik.asi` рядом с этим файлом ставить нельзя: оба плагина патчат одни и
те же шесть байтов, и это load-order roulette.

Поддерживается только чистый 32-bit `GAME_10US_HOODLUM` (image base
`0x00400000`). Проверяется PE и marker `*(uint32_t*)0x401000 == 0x16197BE9`, а
затем точный prologue `56 8B F1 8B 46 18`. При несовпадении hook не ставится.
Именованный mutex `Local\\GTA-SA-Remaster-Unified-Animation-ASI` не позволяет
второй копии патчить процесс. `DllMain` не читает INI, не выделяет память и не
патчит код; ASI loader должен вызвать экспорт `InitializeASI` после загрузки.

## Порядок кадра

1. trampoline вызывает vanilla `UpdateRpHAnim`;
2. если база загружена, MM заменяет только pose PLAYER (root translation и root
   motion из базы отбрасываются, перемещение `CPed` остаётся владельцем игры);
3. reviewed IK применяется ко всем eligible ped (player тоже), с теми же INI
   параметрами и 30-Hz ray cache;
4. вызывается именованный чистый callback slot `g_reactions`; реакция-проход имеет отдельное opt-in включение для look-at, wall brace, slope lean, stair damping, flinch и weather gait;
5. matrices записываются один раз.

Если SMMDB отсутствует/бит, `g_runtimeState=3`: MM отключён, но hook остаётся
активным и работает чистый IK. Если INI `ik.enable=0`, отключается только IK.

## Пространство HAnim

Это не локальные матрицы. В gta-reversed
[`CClumpModelInfo::SetClump`](https://github.com/gta-reversed/gta-reversed/blob/master/source/game_sa/Models/ClumpModelInfo.cpp)
и `CreateInstance` hierarchy flags устанавливаются ровно
`rpHANIMHIERARCHYUPDATEMODELLINGMATRICES | rpHANIMHIERARCHYUPDATELTMS`
(`0x1000 | 0x2000 = 0x3000`), без `0x4000`.
В plugin-sdk/librw definition
[`rphanim.h`](https://github.com/DK22Pac/plugin-sdk/blob/master/plugin_sa/game_sa/rw/rphanim.h)
`rpHANIMHIERARCHYLOCALSPACEMATRICES = 0x4000` означает “space relative to its
root”. librw [`hanim.cpp`](https://github.com/aap/librw/blob/master/src/hanim.cpp)
selects the parent-frame LTM as root when that bit is absent. Поэтому SA live
ped `matrixArray` здесь трактуется as world/LTM, ground hits are already in the
same space, and no root-LTM conversion is inserted. Runtime nevertheless
refuses a hierarchy carrying 0x4000 instead of silently corrupting it.

Для проверки математики `src/pose_space.hpp` содержит explicit
`relative = inverse(parent) * child`, RW column order `(right, up, at, pos)`,
world/local point round-trip и root-motion stripping. `saik::FromColumns` и
`ToColumns` use the RW columns and `saik::Conjugate` is the inverse of a unit
quaternion; no RW/samm conjugation is invented beyond this inverse operation.

## INI

```ini
[anim]
debug_log=0
[mm]
enable=1
database=remaster_mm.smmdb
search_period=6
inertializer_halflife=0.12
trajectory_halflife=0.18
[ik]
enable=1
max_distance=65.0
ray_rate_hz=30.0
ray_start=0.45
ray_length=1.50
max_step_up=0.45
max_step_down=0.45
max_pelvis_drop=0.40
max_pelvis_raise=0.05
max_foot_tilt_deg=35.0
ankle_height=0.09
foot_halflife=0.05
pelvis_halflife=0.08
tilt_halflife=0.06
[reactions]
# Every reaction is opt-in; defaults are 0/off and therefore preserve vanilla output.
look_at_enable=0
look_at_strength=1.0
wall_brace_enable=0
wall_brace_strength=1.0
slope_lean_enable=0
slope_lean_strength=1.0
stair_pelvis_enable=0
stair_pelvis_strength=1.0
flinch_enable=0
flinch_strength=1.0
weather_gait_enable=0
weather_gait_strength=1.0
# Buildings/objects LOS only; total horizontal rays per game frame is capped.
wall_ray_budget=8
wall_ray_rate_hz=30.0
wall_ray_length=0.80
wall_max_distance=30.0
```

Для сохранения совместимости с reviewed IK ASI параметры `[ik]` также читаются из соседнего `remaster_ik.ini`, если этот файл существует; иначе используется `remaster_anim.ini`. Имена и значения IK-параметров не менялись.

## Реакции: источники игры и ограничения

Wall-brace использует `CWorld::ProcessLineOfSight` (`__cdecl`, `0x56BA00`)
с порядком параметров из gta-reversed `World.h`: origin, target, `CColPoint`,
entity и восемь флагов. Включаются только buildings и objects. Лучи проходят
только на игровом потоке внутри существующего `UpdateRpHAnim`, имеют общий
лимит на кадр (`wall_ray_budget`, по умолчанию 8), кэш на педа и частоту
обновления (`wall_ray_rate_hz`). Педы дальше `wall_max_distance` (30 м по
умолчанию) не трассируются.

Flinch не требует нового hook: кадр за кадром читается `CPed::m_fHealth`
(`+0x540`). Снижение с debounce создаёт событие. `m_pLastEntityDamage`
(`+0x764`) и матрица `CPlaceable::m_matrix` (`+0x14`, позиция `CMatrix::m_pos`
`+0x30`) дают направление, если указатель валиден; при ошибке используется
нейтральное направление. Состояние сбрасывается по ped/clump identity и при
восстановлении здоровья, что закрывает обычный случай повторного использования
слота пула.

Weather gait остаётся opt-in. До MM текущие кэшированные surface/weather данные
преобразуются в масштаб скорости желаемого движения и положительную прибавку к
halflife траектории; затем тот же gait применяется reaction-pass. При
`weather_gait_enable=0` поля TickInput остаются default, поэтому путь сохраняет
битовый no-op.

## Сборка

Portable tests use the published headers by relative include directories
`../ik/include` and `../mm/include`; the loader is the canonical
`<samm/samm_db_io.hpp>` from `mm/include`; no loader copy is kept in this module.

```sh
./ci-linux.sh
./ci-msvc.sh Release       # Visual Studio, Win32
```

Linux CI runs C++17 with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion
-Werror -D_GLIBCXX_ASSERTIONS -fsanitize=address,undefined`, and also runs the
same tests with `-O3 -std=c++20`.
