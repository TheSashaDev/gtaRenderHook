# saanim (офлайн)

`saanim` — Python 3.12-инструменты для синтетических тестов и файлов, которыми владеет пользователь. Зависимости: стандартная библиотека и `numpy`. Rockstar-файлы в репозитории не поставляются.

## Использование

```bash
PYTHONPATH=. python -m saanim --help
PYTHONPATH=. python -m unittest discover -v
```

API: `saanim.ifp.read_ifp/write_anp3`, `saanim.bvh.parse_bvh`, `saanim.retarget.retarget`, `saanim.rw.parse_dff`, `saanim.export.write_mmdb`. Для MMDB-лоадера C++17 используйте `samm_db_io.hpp`; он заполняет ровно `samm::Skeleton`, `samm::Clip`, `samm::ClipFrame` из `include/samm/samm.hpp`.

## Форматы и проверка

ANP3/ANPK сверены с [GTAMods IFP](https://gtamods.com/wiki/IFP). RenderWare — с [binary stream](https://gtamods.com/wiki/RenderWare_binary_stream_file), [Frame List](https://gtamods.com/wiki/Frame_List_(RW_Section)), [HAnim PLG](https://gtamods.com/wiki/HAnim_PLG_(RW_Section)) и [Node Name](https://gtamods.com/wiki/Node_Name_(RW_Section)). ID костей — [gta-reversed eBoneTag](https://gta-reversed.github.io/gta-reversed/eBoneTag_8h_source.html).

Важная неопределённость: wiki указывает для ANP3 int16 time «in seconds», но не фиксирует scale; библиотека хранит исходный int16 без потерь и делает `time_unit` явным (по умолчанию 1/30 с). Для неизвестных полей сохраняются flag и сырые квантизованные значения; произвольные лишние байты не допускаются.

## Лицензии и данные

CMU motion capture и 100STYLE с CC BY допустимы при атрибуции. Bandai Namco CC BY-NC — только некоммерческое использование. LaFAN1 и Mixamo намеренно не используются. Пользователь сам отвечает за права на входные DFF/IFP/BVH.

## Известные ограничения

Полная игровая иерархия bind-позы берётся из пользовательского DFF; встроенный список костей описывает имена/ID и типовую иерархию. ANPK читается как безопасное дерево секций без записи. Для DFF поддержан Frame List/HAnim/Frame plugin, не геометрия, Skin PLG или все варианты vendor plugins. `json2ifp` CLI требует явную схему JSON; lossless conversion доступна через Python API.

### JSON schema

`ifp2json` выдаёт `schema: "saanim-ifp-json-v1"`: корень содержит `name`, `time_unit`, `lenient`, `trailing_b64`, `animations`; animation содержит `name`, `flag`, `frame_data_size`, `bones`; bone содержит `name`, `type` (3/4), `id`, `frames`; frame содержит decoded `rotation`, `time`, `translation` и сырые `raw_rotation`, `raw_translation`, `raw_time`. Эти raw-поля позволяют `json2ifp` восстановить байт-в-байт исходный ANP3, включая padding при `lenient`.

`Skeleton::Valid()` reviewed-вариант samm принимает корневого родителя `-1`; loader сохраняет именно это соглашение.


Проверка C++ loader выполнена с reviewed samm и реальным saik:
`g++ -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -fsanitize=address,undefined -I. -I../../ik/include -I../../mm/include tests/test_samm_db.cpp`.
FeatureDimensions в reviewed samm равен 27 (старый 33D layout в этом Python exporter не используется для структур Skeleton/Clip/ClipFrame).

## Review/fix notes (v1)

* BVH parsing consumes the declared channel sequence per joint (including a
  six-channel root), accepts CRLF, validates finite positive `Frame Time`, and
  handles `End Site` without treating it as a motion joint. Motion channels are
  retained in their file order; Euler rotations are composed in that order.
* Coordinates are right-handed. The raw Y-up to Z-up map is
  `(x,y,z) -> (x,-z,y)`, whose determinant is +1. CMU/cgspeed BVHs commonly
  face +Z; the retargeter therefore applies a proper 180-degree Z rotation so
  their +Z forward becomes SA/samm local +Y forward (no mirror). Source local
  offsets and root translations use the same basis as rotations. If a source
  uses another forward convention, pass `source_forward`/`sa_forward` explicitly
  to `retarget` and validate a known heading; do not silently mirror left/right.
* CMU's primary FAQ gives the ASF/AMC-to-metre factor
  `(1/0.45)*2.54/100 = 0.056444...` ([CMU FAQ](https://mocap.cs.cmu.edu/faqs.php)).
  That factor is not a universal BVH unit: cgspeed-converted CMU files need it,
  while other BVH sources must provide their own scale. Auto-scaling instead
  measures cumulative rest-pose joint/end-site height to a requested target.
  Retargeting uses SA rest translations for every mapped bone, so target bone
  lengths are normalized to the SA skeleton rather than copied from source.
* `saanim/features.py` mirrors `samm::ExtractFeatureSample` and
  `MakeFeatureVector`: the same feet/hip indices, character-space root
  inverse, central/endpoint derivatives, trajectory offsets `{20,40,60}`
  frames, +Y facing vector, and 27-slot group ordering. A strict g++17
  synthetic cross-check is in `tests/test_feature_crosscheck.py`.
* SMMDB v1 is explicitly little-endian and has no padding. The writer and C++
  loader check magic/version, UTF-8 string bounds, count/size overflow,
  parent ordering, FPS, truncation, and trailing bytes. `Reader` decodes bytes
  rather than reading host structs, so alignment and big-endian hosts cannot
  silently reinterpret records.

## Data licensing guardrails

* CMU permits use in commercially sold products but prohibits reselling the
  database directly, including converted form, and requests CMU/NSF credit
  ([primary terms](https://mocap.cs.cmu.edu/)).
* 100STYLE is CC BY 4.0; retain attribution to Ian Mason, Sebastian Starke,
  Taku Komura and the Zenodo citation.
* Bandai-Namco-Research-Motiondataset-1 is CC BY-NC 4.0 and therefore is
  restricted to non-commercial use and requires attribution ([license](https://github.com/BandaiNamcoResearchInc/Bandai-Namco-Research-Motiondataset/blob/master/dataset/Bandai-Namco-Research-Motiondataset-1/LICENSE)).
* Never bundle or train/ship from LaFAN1 (CC BY-NC-ND 4.0; [primary license](https://github.com/ubisoft/ubisoft-laforge-animation-dataset/blob/master/README.md))
  or Mixamo assets. They are prohibited inputs for this non-commercial mod's
  distributed database unless a separate legal review changes that decision.
