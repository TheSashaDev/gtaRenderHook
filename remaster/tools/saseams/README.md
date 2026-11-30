# SASEAMS — kill the mapper look

Модуль анализирует контакты объектов и земли в GTA San Andreas и готовит данные для собственного Vulkan-рендера. `python -m saseams analyze --game <dir> --zone GAN1,GAN2 --rules seam_rules.json --out ganton_seams.json` создаёт JSON и бинарный `*.bin` (`SASEAM\0\0`, version 1). Бинарный файл содержит ориентированные decal-box записи; JSON хранит имена материалов, полилинии, параметры blend и отчёты floating/clipping.

Анализатор импортирует `satools` из соседней папки `remaster/tools/satools` (путь считается от расположения `saseams/analyzer.py`). COL material byte сопоставляется с порядковым индексом `surfinfo.dat`; классификация: явные имена terrain/ground/grass/road/land и surface names, затем fallback для крупных (>30 units) преимущественно горизонтальных мешей. В production лучше дать явный список terrain-моделей.

SA IPL хранит quaternion inverse/conjugate для local-to-world (подтверждение: [gta-map-continuation](https://github.com/FatalityDevelopment/SocomMapBuilder/blob/master/docs/gta-map-continuation.md)); загрузчик применяет conjugate, а синтетический API позволяет передать уже world-space mesh.

RNM normal blending основан на [Blending in Detail](https://blog.selfshadow.com/publications/blending-in-detail/). Height blend — распространённый height-map weighted transition; в шейдере он ограничен world-height band и разбивается noise. Номера привязок в шейдерах (set 0) условные: точные set/binding задаются при встраивании в рендер.
