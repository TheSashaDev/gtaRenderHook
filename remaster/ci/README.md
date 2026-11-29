# CI ремастера

Вся сборка и проверка идут через один workflow, `remaster`. Он запускается на каждый push в ветку `remaster`. В workflow три задачи:

- **linux**: переносимые тесты всех модулей. Это GCC 14 с ASan/UBSan, Python-инструменты и компиляция GLSL через glslangValidator.
- **msvc**: сборка и тесты под MSVC в 4 вариантах (Win32/x64 × Release/Debug). Готовые плагины (.asi) выкладываются артефактом `remaster-plugins-*`.
- **renderer**: полная сборка рендера SA (x64 render driver + x86 render hook), так же, как в апстримном `cmake.yml`. Артефакт называется `gtasa-renderhook`.

## Установка (один раз)

GitHub-токен бота не может создавать файлы в `.github/workflows/`, поэтому этот шаг делает владелец репозитория:

1. Открыть вкладку **Actions** форка и включить workflows (в форках они по умолчанию выключены).
2. Создать файл `.github/workflows/remaster.yml` в ветке `remaster` с содержимым из [`remaster.yml`](remaster.yml) и закоммитить.

Дальше workflow трогать не нужно: вся логика лежит в `remaster/ci/*.sh`, `*.ps1` и в скриптах модулей.

## Как модуль подключается к CI

- `remaster/<модуль>/ci-linux.sh` — запускается из корня репозитория на Ubuntu 24.04.
- `remaster/<модуль>/ci-msvc.sh <Win32|x64> <Release|Debug>` — запускается из корня репозитория на Windows (bash).

Диспетчеры `linux.sh` и `msvc.sh` сами находят эти скрипты. Если упал хотя бы один, падает вся задача.

## Логи

Каждая задача публикует свой лог (`ci.log` и `RUN.txt` со статусом и коммитом) в отдельную ветку:

- `ci-logs/linux`
- `ci-logs/msvc-<arch>-<config>`
- `ci-logs/renderer`

Так логи читаются через обычный GitHub API, без интерфейса Actions.
