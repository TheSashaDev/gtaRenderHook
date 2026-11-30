# sapipe

`sapipe` строит данные ремастера из **собственной легальной установки игрока**
GTA San Andreas. Файлы Rockstar не распространяются и не копируются в пакет:
`gta.dat`, IDE/IPL/IMG, DFF/TXD/COL и зоны читаются только из `--game`, а
результат записывается только в `--out`.

## Использование

```bash
PYTHONPATH=.:../satools:../satex python3 -m sapipe build \
  --game "$HOME/Games/GTASA" --out ./build --region ganton --jobs 4
```

`--region ganton` использует зоны `GANTON`/`GAN*` из `data/info.zon` или
`data/map.zon`; если зоны нет, применяется консервативный fallback-бокс SA
`x=2200..2560, y=-1800..-1600`. `--region all` обрабатывает всю карту.
Можно выбрать стадии `--only scan,extract,textures,meshes,seams,scatter,manifest,package`
и принудительно пересобрать их с `--force`. Повторный запуск использует SHA-1
кэши входов, конфигурации и версии инструмента. Кэш текстур ведётся отдельно
для каждого TXD, поэтому изменение одного архива не пересобирает остальные.

## Настоящий TXD-декодер

Встроенный пакет `satxd` читает PC RenderWare 3.6 Texture Dictionary (chunk
`0x16`) и Texture Native (`0x15`) для платформ D3D8 (`8`) и D3D9 (`9`). Он
обрабатывает filter/address flags, name/mask, 1555/565/4444/LUM8/8888/888,
PAL4/PAL8, DXT1/DXT3/DXT5, mip-level size prefixes, alpha/cube flags и безопасно
пропускает extension chunks. Имена текстур нормализуются в lowercase.

Пиксели декодируются в RGBA8 numpy-массивы. Albedo проходит через satex
color-aware mip processing и кодируется в BC7; normal (плоская generated map)
кодируется в BC5, ORM (AO/roughness/metal defaults) — в BC7. Если TXD
повреждён или формат неизвестен, sapipe не выпускает fake DDS: texture
пропускается, а ошибка попадает в stage failures и `build_report.json`.

## Результат

В каталоге `out/remaster` создаются настоящие DDS:
`textures/<txd>/<texture>_{albedo,normal,orm}.dds`,
`textures/manifest.json` (ключи `txd/texture`, схема renderer),
`hlod/world.sahl`, `seams/seams.json` и `seams/seams.bin`,
`scatter/procobj_remaster.dat` и `package.json`. `build_report.json` содержит
время стадий, количество файлов и ошибки отдельных ресурсов. Один повреждённый
DFF/TXD не отменяет остальные активы.

## Законность и безопасность

Пользователь должен иметь право использовать установленную копию игры.
Инструмент не является дистрибутивом игры, не содержит Rockstar assets и
никогда не записывает внутрь каталога игры. Путь сравнивается без учёта
регистра, поэтому это безопасно и при Linux-монтировании Windows-дерева.

Форматные ориентиры: [Texture Dictionary](https://gtamods.com/wiki/Texture_Dictionary_(RW_Section)),
[Texture Native Struct](https://gtamods.com/wiki/Texture_Native_Struct),
[Raster](https://gtamods.com/wiki/Raster_(RW_Section)),
[librw D3D9](https://github.com/aap/librw/blob/master/src/d3d/d3d9.cpp),
[librw D3D8](https://github.com/aap/librw/blob/master/src/d3d/d3d8.cpp).
