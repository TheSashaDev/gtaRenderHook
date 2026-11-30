# saproc

`saproc` is a Python 3.10+ **offline transformer** for a player's GTA San Andreas
`data/procobj.dat` and `data/plants.dat`. It writes loose files suitable for a
mod-loader; it never edits the input and ships no Rockstar game files.

## Usage

```sh
PYTHONPATH=. python3 saproc.py \
  --procobj /path/to/data/procobj.dat --plants /path/to/data/plants.dat \
  --preset dense --surface-area GRASS=1200 --surface-area WOODLANDGROUND=800 \
  --out ./loose-data/data
```

The output directory contains `procobj.dat`, `plants.dat` (when supplied), and
`saproc-manifest.json`. `--surface-area NAME=M2` is optional and may be repeated;
without it the manifest count is zero and no count-based pool rejection can be
made. `--overrides config.json` accepts, for example:

```json
{"GRASS": {"density_factor": 1.25, "spacing_factor": 0.9}, "*": {"density_factor": 1.0}}
```

The parser retains comments, blank lines, unknown lines, ordering, and original
numeric spelling on an untouched round trip. Changed records are emitted with
canonical whitespace. `;the end` in `plants.dat` remains in place.

## Presets and safety

| preset | procedural-object density | spacing written | plants.dat density | draw/stream radius |
|---|---:|---:|---:|---:|
| `vanilla` | 1× | 1× | 1× | 340 m (engine cap) |
| `dense` | 2× | ÷√2 | 2× | 340 m |
| `ultra` | 3× | ÷√3 | 3× | 340 m |

For either random or grid placement, the estimate is `surface_area / spacing²`
per procobj row and summed by surface. The estimate is conservative only for
planning: clipping, triangle shape, streaming, pool contention, model type, and
camera position can reduce actual placement. A run with an area estimate above
150 refuses by default. 150 is the verified temporary-`CObject` ceiling; the
underlying `ProcObjectMan_c` list has 512 entries, but not every entry can become
an ordinary temporary CObject. The tool also refuses a requested draw radius
above the verified 340 m engine constant. `procobj.dat` has no draw-radius field,
so this is a validation/reporting control, not a hidden hard-code patch.

For source-backed limits, units, and caveats see [RESEARCH.md](RESEARCH.md).
The synthetic-only tests run with:

```sh
./ci-linux.sh
```

This runs under `../../../build/ci/saproc` relative to this directory and does
not require a game installation.

## Legal / safety

Use on the player's own legally obtained copy and keep backups. The tool is
not affiliated with Rockstar Games, distributes no game assets, and writes only
new loose output files.
