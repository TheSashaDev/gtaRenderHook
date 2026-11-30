# satex (офлайн)

`satex` — небольшой детерминированный Python 3.12 инструмент для подготовки PBR-наборов для некоммерческого ремастера GTA San Andreas. Он не скачивает и не содержит файлов Rockstar: тесты используют синтетические изображения. Зависимости — только NumPy и Pillow.

## Установка и команды

```bash
PYTHONPATH=. python -m satex ingest ./source
PYTHONPATH=. python -m satex validate ./source --json report.json
PYTHONPATH=. python -m satex build ./source -o ./dds
PYTHONPATH=. python -m satex inspect ./dds/material_alb.dds
PYTHONPATH=. python -m satex manifest overrides.json --create
```

Каждая папка/набор распознаётся по `_Color`, `_NormalGL`, `_NormalDX`, `_Roughness`, `_Metalness`, `_AmbientOcclusion`, `_Displacement`, `_Opacity` ambientCG и `_diff`, `_nor_gl`, `_nor_dx`, `_rough`, `_metal`, `_ao`, `_disp`, `_arm` Poly Haven. `NormalDX`/`nor_dx` инвертируется по зелёному каналу в OpenGL +Y. Без AO/metal используются 1/0; без roughness используется `--default-roughness`; gloss преобразуется как `1-gloss`.

## Форматы и соглашения

`<name>_alb` — sRGB (BC7_UNORM_SRGB, alpha допускается), `<name>_nrm` — tangent-space OpenGL +Y (BC5_UNORM XY, Z восстанавливается), `<name>_orm` — linear R=AO/G=roughness/B=metalness (BC7_UNORM), `<name>_hgt` — linear (BC4_UNORM). Fallback RGBA8 можно применять при отладке. DDS всегда пишет DX10 header и полную цепочку mipmap.

Албедо проверяется по безопасному ориентиру 30–243 sRGB. Результаты проверки имеют `warning` и `error`; CI получает код 2 при error. Проверяются metalness, roughness extremes, normal length/convention hint (a heuristic only; image data cannot prove Y orientation), power-of-two, wrap seams и alpha declaration.

Mipmap албедо фильтруется в linear и кодируется обратно в sRGB; normal mip усредняется и нормализуется; alpha-cutout имеет coverage remap по методу Castaño. Для normal variance имеется Toksvig-style roughness helper.

## Источники и ограничения

- ambientCG docs: <https://docs.ambientcg.com/updates/2023/08/29/minor-changes-to-the-filename-structure-of-pbr-materials/>
- Exact Poly Haven suffix table (independent importer documentation): <https://arcbrush.com/docs/texturing/poly-haven/>
- Exact ambientCG suffix table (independent importer documentation): <https://arcbrush.com/docs/texturing/ambientcg/>
- Poly Haven technical standards: <https://docs.polyhaven.com/en/technical-standards/textures>
- Substance PBR guide: <https://www.adobe.com/learn/substance-3d-designer/web/the-pbr-guide-part-2>
- Castaño alpha mipmaps: <https://www.ludicon.com/castano/blog/articles/computing-alpha-mipmaps/>
- Toksvig normal variance background: <https://www.gamedevs.org/uploads/mipmapping-normal-maps.pdf>
- Microsoft DDS layout: <https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dx-graphics-dds-pguide>
- Microsoft BC7 and mode 6: <https://learn.microsoft.com/en-us/windows/win32/direct3d11/bc7-format-mode-reference>
- Microsoft BC4/BC5: <https://learn.microsoft.com/en-us/windows/win32/direct3d10/d3d10-graphics-programming-guide-resources-block-compression>
- Khronos BPTC: <https://github.com/KhronosGroup/DataFormat/blob/main/bptc.txt>

Встроенный BC7 — простой mode-6 single-subset encoder, качество и скорость хуже production encoder; decoder поддерживает только mode 6. Для production рекомендуется подключить внешний Compressonator/texconv hook (в этой версии CLI hook не включён). BC4/5 также используют простой endpoint fit. TIFF/EXR и UDIM не являются отдельными pipeline-фичами; базовые Pillow-форматы работают. Название и параметры манифеста должны оставаться lowercase `txd/texture` (так ключ проверяет рендер).
