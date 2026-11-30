# Entity Culling для GTA San Andreas (RU)

Проект — безопасный каркас ASI для **GTA SA 1.0 US Hoodlum, 32-bit**. Идея похожа на Minecraft Entity Culling: дорогой render-side `PreRender` можно пропустить для невидимого ped/vehicle, но simulation не трогается. Hook `CPed::PreRender` проверяет семь байт `83 B9 30 05 00 00 32`, опубликованные sa-engine как exact signature; перед выпуском всё равно нужен запуск на чистом exe. Live-object adapter теперь читает только поля с двумя независимыми источниками: player, mission, vehicle occupancy, conservative ped states, damage/death, physical activity, camera target/cutscene and pure frustum planes. Unknown/invalid values remain fail-open. Vehicle hook and occlusion rays remain disabled.

## Сборка

Из корня репозитория:

```sh
remaster/entity-culling/ci-linux.sh
remaster/entity-culling/ci-msvc.sh Win32 Release
remaster/entity-culling/ci-msvc.sh x64 Release
```

Win32 MSVC собирает `entity-culling.asi` со static runtime и копирует его в `build/artifacts/`. x64 собирает только portable tests. ASI использует проверенную инфраструктуру `hooking.hpp`: PE/version guard, абсолютные VA, idempotent `InitializeASI`; `DllMain` only records the module and disables thread callbacks (no loader-lock work), отсутствие I/O/CRT при patching, и deferred INI/logging.

## Установка и INI

Положите `entity-culling.asi` в каталог игры рядом с `gta_sa.exe`. Скопируйте `entity-culling.ini` рядом с ASI; пример — `entity-culling.ini.example`:

```ini
[culling]
enable=true
occlusion_enable=false
minimum_radius_m=15.0
hidden_frames=3
ray_budget_per_frame=8
max_cache_age_frames=12
debug_log=false
```

* `enable` — общий kill switch.
* `occlusion_enable` — reserved optional ray path; сейчас false, так как ProcessLineOfSight queue ещё не подключена. Unknown/pending ray всегда видим.
* `minimum_radius_m` — внутри радиуса culling запрещён, по умолчанию 15 м.
* `hidden_frames` — temporal hysteresis: по умолчанию три последовательных скрытых результата; visible восстанавливает сразу.
* `ray_budget_per_frame` — bounded round-robin budget.
* `max_cache_age_frames` — устаревший cache должен fail-open (поле подготовлено в core).
* `debug_log` — лог/OutputDebugString counters, не экранный overlay.

## Что безопасно

Decision core работает только с immutable snapshot и не вызывает RenderWare, AI, collision или allocator. Safety-list всегда visible: player и его vehicle, mission/script/cutscene actors, occupants, camera target/first-person vehicle, physics/damage, gameplay-visible, attachments, transitions, invalid/unknown state. Frustum проверяется до optional occlusion; NaN/Inf fail-open. Нет раннего выхода из `ProcessControl`, `UpdateAnim` или любого simulation/tick пути. Нельзя очищать `m_bIsVisible`, удалять entities из world lists, менять streaming или подавлять `ProcessPedsAfterPreRender`.

## Что именно cull-ится

Текущая версия реально пропускает только `CPed::PreRender` для verified-safe peds, которые находятся вне read-only camera frustum три последовательных кадра. Player, mission/script, occupants/near-player-vehicle, active physics, damage, cutscene, camera target, transitions and unknown state always call original. Occlusion ray budget remains reserved but disabled until a main-thread-only ray queue is implemented.

## Как измерить выигрыш

Сначала сделайте baseline без ASI и запишите p50/p95/p99 frame time (PresentMon/RTSS или профайлер) в одном сохранении. Выберите плотный участок Ganton/Grove Street, где стабильно видно **30+ peds**, одинаковое время суток, погода, направление камеры и traffic density. Повторите одинаковый маршрут 5–10 раз; затем включите plugin, сравните медианы и хвосты. Отдельно измеряйте время `PreRender`, draw calls и не только FPS. Проверяйте, что выигрыш не куплен pop-in или mission/physics ошибками.

## In-game checklist до включения culling

1. Exact clean Hoodlum exe: PE32, marker, MD5 `170b3a9108687b26da2d8901c6948a18`.
2. Debugger: bytes по `0x5E8A20` сверены с публично задокументированным signature; trampoline target и stolen instructions — целые инструкции.
3. Player alone, player vehicle/first-person, dense traffic/crowd.
4. Mission/scripted peds, cutscene, replay, wanted events, phone/weapon/aiming.
5. Hit/ragdoll/fall/landing/fire, recently damaged and vehicles with occupants.
6. Interiors behind walls/doors/glass/stairs; foliage/alpha/particles; LOD/Project2DFX.
7. Teleport, fade, camera cut/FOV change, streaming fly-through and memory pressure.
8. SilentPatch + exactly one limit adjuster, then 30-minute soak.
9. Zero crashes/deadlocks, mission/script failures, physics divergence, permanent pop-in or RenderWare corruption.

См. `PROVENANCE.md` для источников и точного списка того, что пока не hook-ается.
