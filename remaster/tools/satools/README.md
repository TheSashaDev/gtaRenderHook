# satools

Набор **read-only** парсеров для собственного установленного GTA San Andreas
PC 1.0 US. Программа не содержит и не распространяет файлы Rockstar: пути к
`data/`, `.img`, `.ide`, `.ipl`, `.col` и другим ресурсам читаются только из
`--game` во время запуска.

## Использование

```bash
PYTHONPATH=. python -m satools inventory --game /path/to/GTASA --zone GAN1,GAN2 --out ganton.json
PYTHONPATH=. python -m satools scatter --game /path/to/GTASA --zone GAN1 \
  --rules scatter_rules.json --seed 42 --out scatter.bin
```

`inventory` ищет IDE/IPL/COL регистронезависимо, читает loose IPL и binary
stream IPL из IMG, связывает `lod` stream-файла с индексом INST исходного
текстового IPL и печатает сводку. `scatter` использует collision-треугольники
и выдаёт наш формат `SASC`, а не vanilla `procobj`: `SASC`, little-endian
`uint16 version`, `uint32 count`, затем `3f position + 4f quaternion + f scale
+ uint32 model_id`.

## Форматы и источники

* IMG: [GTAMods IMG archive](https://gtamods.com/wiki/IMG_archive), 2048-byte
  sectors, VER1 `.dir/.img` и VER2.
* IDE: [Item Definition](https://gtamods.com/wiki/Item_Definition), section/end
  syntax и comma/space rows.
* IPL: [Item Placement](https://gtamods.com/wiki/Item_Placement), включая
  `bnry`, 76-byte header, 40-byte INST records и 48-byte CARS records.
* COL: [Collision File](https://gtamods.com/wiki/Collision_File) и
  [gta-reversed COL helpers](https://gta-reversed.github.io/gta-reversed/ColHelpers_8h_source.html).
* DAT/ZON: [gta.dat](https://gtamods.com/wiki/Gta.dat),
  [ZONE](https://gtamods.com/wiki/ZONE), procobj columns
  ([reference](https://gtaforums.com/topic/980558-increase-foliage-draw-distance/)).

## Известные неопределённости

* У IDE существует несколько игровых/инструментальных вариантов полей;
  неизвестные поля сохраняются как raw tokens, а стандартные `objs/tobj`
  варианты с MeshCount распознаются эвристикой по числу полей.
* Для бинарного IPL документированная таблица называет первые шесть counts
  `INST/CULL/GRGE/ENEX/CARS/PICK`, но неизвестные секции оставлены raw.
* COL3 shadow mesh имеет неодинаково описанные в инструментах count/offset
  поля; базовые offsets читаются по опубликованной схеме, shadow records
  сохраняются только когда диапазон однозначен.
* Правила scatter JSON — формат проекта, не Rockstar. Если surface material
  не имеет правила, он пропускается; пример `scatter_rules.json` содержит
  демонстрационные model IDs, которые нужно заменить под свой мод.
