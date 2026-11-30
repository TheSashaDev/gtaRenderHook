# Установка (RU)

Инструкция описывает только то, что заявлено packaging/readme модулей.
Пакет не содержит игру или Ultimate ASI Loader.

## Перед установкой

1. Закройте GTA SA и сделайте backup каталога игры.
2. Нужна **легальная GTA San Andreas PC 1.0 US, 32-bit, HOODLUM**. Для
   `remaster_anim.asi` executable проверяется как `GAME_10US_HOODLUM`, image base
   `0x00400000`, marker `*(uint32_t*)0x401000 == 0x16197BE9` и prologue
   `56 8B F1 8B 46 18` на `0x532B20`. Если проверка не совпала, animation hook
   не ставится — не пытайтесь обходить guard.
3. Установите отдельно Win32 **Ultimate ASI Loader**. Его proxy DLL в пакет не
   входит; upstream/package описывают обычно `dinput8.dll`, также возможен
   Win32 `vorbisFile.dll`. Не кладите две DLL, претендующие на одно имя.

## Установка файлов

1. Распакуйте release archive в корень игры, сохранив вместе каталоги
   `shaders/`, `plugins/`, `remaster/`, `tools/`. Не переименовывайте `shaders/`:
   драйвер ищет/компилирует shader files относительно каталога игры/driver.
2. Не копируйте в архив `gta_sa.exe`, IMG/DAT/IPL/IDE/COL/DFF/TXD, extracted
   textures, scripts or audio.
3. Загрузчик должен увидеть ASI в `plugins/` (upstream также описывает `scripts/`
   и корень как поддержанные места). Запускаемый рендерный пакет содержит
   `gta_sa_render_hook.asi` и 64-bit `gta_sa_render_driver.exe`.
4. Запустите игру. Если модуль не совместим с образом, он должен fail closed;
   сохраните `.log`/debug output перед повторными попытками.

Upstream renderer в README называет новый Vulkan путь экспериментальным и
RTX-only на текущем описанном этапе. Поэтому наличие подходящей видеокарты и
Vulkan-драйвера необходимо проверять на конкретном release; FPS и полная
совместимость не гарантируются.

## Конфигурация

Конфигурация ASI лежит рядом с соответствующим модулем/ASI:

- `remaster_anim.ini` — `[anim]`, `[mm]`, `[ik]`, `[reactions]`; если рядом
  существует `remaster_ik.ini`, unified ASI читает из него только `[ik]`.
- `entity-culling.ini` — `[culling]`.
- `telemetry.ini` — `[telemetry]`.
- packaging `default.ini`/`renderer.ini` — `[renderer]`.

Полный список ключей с effective defaults см. в [CONFIG.md](CONFIG.md).
Важная деталь: packaged `anim.ini` с `[animation] enable=false` не является
ключом, который читает текущий `remaster_anim.asi`; не используйте его как
kill-switch unified ASI. Для MM/IK пользуйтесь `[mm] enable` и `[ik] enable`.

## Offline asset pipeline на своей копии

Pipeline не меняет `GameDir` и пишет только в `OutDir`.

```powershell
.\tools\run_pipeline.ps1 -GameDir 'C:\Games\GTA San Andreas' -OutDir '.\remaster-generated'
```

или:

```bat
tools\run_pipeline.bat "C:\Games\GTA San Andreas" ".\remaster-generated"
```

При первом запуске wrapper создаёт 64-bit Python 3.10+ venv и устанавливает
`numpy` и `Pillow`; согласно packaging README это требует доступа к сети.
После сборки проверьте `build_report.json`, manifest и ошибки стадий. Pipeline
может запускаться выборочно через `sapipe build --only scan,extract,textures,meshes,seams,scatter,manifest,package` и принимает `--force`; точные опции см. `tools/sapipe/README.md`. Права на входные файлы и лицензии остаются ответственностью игрока.

## Удаление

Закройте игру и удалите **только файлы release package**: ASI/EXE, его
`shaders/`, `plugins/`, `remaster/`, `tools/` и созданные pipeline output.
Оригинальные game files не трогайте. Ultimate ASI Loader удаляйте отдельно,
если он больше не нужен другим ASI-модам.

## Troubleshooting

| Сообщение/симптом | Значение и действие |
|---|---|
| `anim: database loaded` | Unified animation ASI прочитал SMMDB и MM может работать для PLAYER; это не доказательство in-game визуальной корректности. |
| `anim: database missing or invalid; pure IK mode` | SMMDB отсутствует/бит или не прошёл проверку; MM выключен, hook остаётся, работает чистый IK. Проверьте `mm.database` и файл рядом с ASI. |
| `anim: disabled after exception` | ASI отключил свой runtime после C++/SEH exception; не обходите это, сохраните лог и отключите модуль. |
| `anim: hook...` / `anim: ABI...` | Диагностика установки hook/ABI; при неправильном exe hook должен отказаться от установки. |
| Нет эффекта culling | Проверьте `culling.enable`; `occlusion_enable` в текущей реализации не включает рабочую LOS queue: unknown/pending всегда visible. |
| Telemetry CSV не появляется | Проверьте `telemetry.enable`, путь `csv_path`, доступ к каталогу игры и что ASI действительно загрузился. Sampler пишет CPU frame timing, не GPU. |
| Рендер не стартует после установки | Временно уберите release files, проверьте Win32 loader, не занято ли имя proxy другой DLL, наличие `shaders/`, версию exe и Vulkan/RTX требования upstream. |
| Видны только legacy текстуры | Это ожидаемый fallback streaming: PBR override появляется после mip read/upload; streaming adapter ещё является integration boundary, поэтому GPU validation обязательна. |
| Конфликт animation | Не устанавливайте рядом `remaster_ik.asi`: оба старых/нового пути используют hook `0x532B20`. |

Если README не документирует конкретную строку, считайте её внутренней
диагностикой, а не обещанием поведения. Не заменяйте оригинальные assets и не
скачивайте exe из mod package.

## First-launch safety / Безопасный первый запуск

The release contains `glslangValidator.exe` beside the render driver. It is
mandatory: `VulkanShader.cpp` launches this exact file from the driver directory
to compile shaders on first use; a package without it is invalid. Do not remove
or replace it with a PATH-only installation.

For recovery, back up the root-level `rh_config.cfg`, copy
`remaster/rh_config.safe.json` to the game root as `rh_config.cfg`, and launch
once. This safe-mode preset forces Raster mode and disables all optional
EngineConfigBlock features. Restore the backup after the renderer starts.

Пакет содержит обязательный `glslangValidator.exe` рядом с драйвером. Он нужен
`VulkanShader.cpp` для компиляции шейдеров при первом запуске; пакет без него
недействителен. Для восстановления сохраните корневой `rh_config.cfg`,
скопируйте `remaster/rh_config.safe.json` в корень под именем `rh_config.cfg`,
запустите игру один раз и затем восстановите резервную копию.
