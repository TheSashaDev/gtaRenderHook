# GTA San Andreas Remaster (некоммерческий пакет)

Это пакет кода и собранных компонентов для **легальной PC-версии GTA San Andreas 1.0 US**. Это не дистрибутив игры. В пакете нет файлов Rockstar: `gta_sa.exe`, IMG/DAT/IPL/IDE/COL/DFF/TXD, скриптов, аудио, текстур и извлечённых данных карты.

## Установка

1. Закройте игру и сделайте резервную копию папки игры.
2. Скопируйте содержимое пакета в корень игры. Не разделяйте каталоги `shaders/`, `plugins/`, `remaster/` и `tools/`.
3. Если ASI-загрузчик ещё не установлен, установите его отдельно. Ultimate ASI Loader имеет лицензию MIT, но мы намеренно не распространяем его proxy DLL. Для GTA SA 1.0 US обычно используется имя `dinput8.dll`; поддерживается также Win32-вариант `vorbisFile.dll`. Следуйте инструкции и лицензии самого загрузчика.
4. Запустите игру. ASI-модуль — `gta_sa_render_hook.asi`, 64-битный помощник — `gta_sa_render_driver.exe`. ASI-загрузчик ищет ASI в `plugins/` (а также поддерживает `scripts/` и корень игры). INI каждого плагина лежит рядом с ASI в `plugins/`: `remaster_anim.ini`, `entity-culling.ini`, `telemetry.ini` и `lodfix.ini`.
5. После первого запуска при необходимости измените файлы в `remaster/`. В пакете приведены консервативные значения по умолчанию.

Рендерер во время работы загружает/компилирует файлы из `shaders/`. Не переименовывайте этот каталог. `glslangValidator.exe` является обязательным продуктом сборки/исполнения, а не файлом Rockstar; gate отклоняет пакет без него.

## Офлайн-инструменты

В `tools/` находятся пакеты Python проекта: `sapipe` (включая `satxd`), `satools`, `satex`, `samesh`, `saseams`, `saanim`, `saperf` и `sahlod`; `saproc` включается при наличии. Они читают ресурсы из указанной пользователем папки игры и записывают результат в отдельную папку; каталог игры не изменяется, его содержимое в пакет не попадает.

PowerShell:

```powershell
.\\tools\\run_pipeline.ps1 -GameDir 'C:\\Games\\GTA San Andreas' -OutDir '.\\remaster-generated'
```

Командная строка:

```bat
tools\\run_pipeline.bat "C:\\Games\\GTA San Andreas" ".\\remaster-generated"
```

При первом запуске оболочки создают локальное виртуальное окружение Python и устанавливают `numpy` и `Pillow`, поэтому в этот момент нужен доступ к сети. Проверяйте созданные манифесты перед использованием. За права на входные файлы и лицензии отвечает пользователь.

## Ограничения

Релиз предназначен только для некоммерческого одиночного использования. Целевая версия — GTA San Andreas PC 1.0 US и соответствующая этому пакету ветка рендера. Совместимость с другими exe, пиратскими копиями, сетевыми клиентами и сторонними конверсиями не гарантируется. Для удаления удалите файлы пакета, не затрагивая оригинальные файлы игры.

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
