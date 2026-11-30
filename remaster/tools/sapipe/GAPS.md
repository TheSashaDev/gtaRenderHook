# Gaps and adapters

* `samesh` импортируется только через адаптер в `sapipe/pipeline.py`, потому
  что его API помечен как provisional. Используются `read_dff`, `Instance`,
  `build_hlod` и `write_sahl`.
* `satex` не декодирует Rockstar TXD напрямую. Это закрыто локальным модулем
  `satxd`: он читает PC RenderWare 3.6 D3D8/D3D9 Texture Native и декодирует
  RGBA8, DXT1/3/5, 1555/565/4444/LUM8/PAL4/PAL8. После декодирования используются
  BC7 mode 6 и BC5 кодеки из satex. Производственные encoder-замены возможны,
  но placeholder texture data больше не создаётся.
* Seam analyzer требует полноценную сцену. sapipe использует настоящий
  `remaster/tools/saseams/seam_rules.json`, если он доступен,
  и передаёт его в analyzer; при ошибке discovery создаётся только пустой
  валидный seam payload, а ошибка записывается в `build_report.json`.
