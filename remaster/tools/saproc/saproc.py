"""Lossless procobj.dat/plants.dat transformer for GTA San Andreas.

The parser deliberately retains every source line.  Only records selected by a
preset are rewritten; comments and unknown lines remain byte-for-byte intact.
"""
from __future__ import annotations
import argparse, json, math, re, sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable

OBJECT_FIELDS = ("surface", "model", "spacing", "min_dist", "min_rot", "max_rot",
                 "min_scale", "max_scale", "min_scale_z", "max_scale_z",
                 "zoff_min", "zoff_max", "align", "use_grid")
PLANT_FIELDS = ("surface", "pcd_id", "slot_id", "model_id", "uv_offset", "r", "g", "b",
                "intensity", "intensity_variation", "alpha", "scale_xy", "scale_z",
                "scale_variation_xy", "scale_variation_z", "wind_bending_scale",
                "wind_bending_variation", "density")

# Verified from ProcSurfaceInfo_c::Init and CPlantMgr/ProcObjectMan in gta-reversed.
PROC_OBJECT_POOL = 512
TEMP_OBJECT_LIMIT = 150
MATRIX_LIMIT = 200
PROC_SURFACE_INFO_LIMIT = 128
PLANT_TRIANGLE_LIMIT = 256
PLANT_ENTITY_CACHE_LIMIT = 40
PROC_OBJECT_STREAM_RADIUS = 340.0
PLANT_STREAM_RADIUS = 100.0

@dataclass
class Record:
    kind: str
    line_no: int
    raw: str
    fields: dict[str, Any] | None = None
    tokens: list[str] | None = None
    newline: str = ""
    dirty: bool = False

    @property
    def is_data(self) -> bool: return self.fields is not None

class DataFile:
    def __init__(self, records: list[Record], kind: str):
        self.records, self.kind = records, kind
    @classmethod
    def parse(cls, text: str, kind: str) -> "DataFile":
        if kind not in {"procobj", "plants"}: raise ValueError("kind must be procobj or plants")
        expected = 14 if kind == "procobj" else 18
        records = []
        for n, raw in enumerate(text.splitlines(keepends=True), 1):
            body = raw[:-2] if raw.endswith("\r\n") else raw[:-1] if raw.endswith(("\n", "\r")) else raw
            nl = raw[len(body):]
            stripped = body.strip()
            if not stripped or (stripped.startswith("#") if kind == "procobj" else stripped.startswith(";")):
                records.append(Record("comment", n, raw, newline=nl)); continue
            toks = body.split()
            if len(toks) != expected:
                records.append(Record("unknown", n, raw, newline=nl)); continue
            try:
                fields = _parse_fields(toks, kind)
            except (ValueError, TypeError):
                records.append(Record("unknown", n, raw, newline=nl)); continue
            records.append(Record("data", n, raw, fields, toks, nl))
        return cls(records, kind)
    @classmethod
    def read(cls, path: str | Path, kind: str) -> "DataFile":
        with open(path, "r", encoding="utf-8", newline="") as fh:
            return cls.parse(fh.read(), kind)
    def write_text(self) -> str:
        out = []
        for r in self.records:
            if r.fields is None or r.tokens is None or not r.dirty: out.append(r.raw); continue
            out.append(_format_fields(r.fields, self.kind) + r.newline)
        return "".join(out)
    def write(self, path: str | Path) -> None:
        with open(path, "w", encoding="utf-8", newline="") as fh:
            fh.write(self.write_text())
    def data(self) -> Iterable[dict[str, Any]]:
        return (r.fields for r in self.records if r.fields is not None)

def _num(s: str) -> float:
    return float(s)
def _parse_fields(t: list[str], kind: str) -> dict[str, Any]:
    if kind == "procobj":
        return dict(zip(OBJECT_FIELDS, [t[0], t[1], float(t[2]), float(t[3]), int(t[4]), int(t[5]),
            float(t[6]), float(t[7]), float(t[8]), float(t[9]), float(t[10]), float(t[11]), int(t[12]), int(t[13])]))
    return dict(zip(PLANT_FIELDS, [t[0], int(t[1]), int(t[2]), int(t[3]), int(t[4]), int(t[5]), int(t[6]), int(t[7]),
        int(t[8]), int(t[9]), int(t[10]), float(t[11]), float(t[12]), float(t[13]), float(t[14]), float(t[15]), float(t[16]), float(t[17])]))
def _fmt(x: Any) -> str:
    if isinstance(x, float): return format(x, ".9g")
    return str(x)
def _format_fields(f: dict[str, Any], kind: str) -> str:
    names = OBJECT_FIELDS if kind == "procobj" else PLANT_FIELDS
    return " ".join(_fmt(f[k]) for k in names)

def _surface_factor(overrides: dict[str, Any] | None, surface: str, key: str, default: float) -> float:
    if not overrides: return default
    v = overrides.get(surface, overrides.get("*", {}))
    if isinstance(v, (int, float)) and key == "density_factor": return float(v)
    return float(v.get(key, default)) if isinstance(v, dict) else default

def preset_factors(name: str) -> tuple[float, float]:
    """Return (density multiplier, spacing multiplier)."""
    try: return {"vanilla": (1.0, 1.0), "dense": (2.0, 1 / math.sqrt(2)), "ultra": (3.0, 1 / math.sqrt(3))}[name]
    except KeyError: raise ValueError("preset must be vanilla, dense, or ultra")

def transform(proc: DataFile, plants: DataFile | None, preset: str, overrides: dict[str, Any] | None = None,
              draw_radius: float = PROC_OBJECT_STREAM_RADIUS, max_objects: int = TEMP_OBJECT_LIMIT,
              surface_areas: dict[str, float] | None = None) -> dict[str, Any]:
    if proc.kind != "procobj": raise ValueError("proc must be procobj")
    if sum(1 for _ in proc.data()) > PROC_SURFACE_INFO_LIMIT:
        raise ValueError(f"procobj has more than verified {PROC_SURFACE_INFO_LIMIT} surface-info slots")
    density_mul, spacing_mul = preset_factors(preset)
    if draw_radius > PROC_OBJECT_STREAM_RADIUS:
        raise ValueError(f"draw radius {draw_radius:g} exceeds verified engine limit {PROC_OBJECT_STREAM_RADIUS:g}m")
    for r in proc.records:
        if r.fields is None: continue
        f = r.fields; s = f["surface"]; before = dict(f)
        dm = _surface_factor(overrides, s, "density_factor", density_mul)
        sm = _surface_factor(overrides, s, "spacing_factor", spacing_mul)
        # Game's Init clamps minDist to 80m; never write a value below that.
        f["spacing"] = f["spacing"] * sm
        f["min_dist"] = max(80.0, f["min_dist"])
        r.dirty = (f != before)
    if plants:
        if plants.kind != "plants": raise ValueError("plants must be plants")
        plant_surfaces = {f["surface"] for f in plants.data()}
        if len(plant_surfaces) > 57:
            raise ValueError("plants.dat has more than verified 57 surface-property records")
        for r in plants.records:
            if r.fields is None: continue
            f = r.fields; s = f["surface"]; before = dict(f)
            dm = _surface_factor(overrides, s, "density_factor", density_mul)
            f["density"] *= dm
            r.dirty = (f != before)
    estimate = expected_objects(proc, surface_areas or {})
    if estimate > max_objects:
        raise ValueError(f"estimated {estimate:.3f} procedural objects exceeds conservative cap {max_objects}")
    return {"preset": preset, "density_multiplier": density_mul, "spacing_multiplier": spacing_mul,
            "draw_radius_m": draw_radius, "estimated_objects": estimate,
            "verified_conservative_cap": max_objects}

def expected_objects(proc: DataFile, surface_areas: dict[str, float]) -> float:
    """Expected count from area in m²: random mode is area/spacing²; grid is an area/spacing² estimate."""
    total = 0.0
    for f in proc.data():
        area = float(surface_areas.get(f["surface"], 0.0))
        if area > 0 and f["spacing"] > 0: total += area / (f["spacing"] ** 2)
    return total

def _load_json(path: str | None) -> dict[str, Any] | None:
    if not path: return None
    x = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(x, dict): raise ValueError("overrides JSON must be an object")
    return x

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Transform GTA SA procobj.dat and plants.dat into loose mod-loader files")
    ap.add_argument("--procobj", required=True); ap.add_argument("--plants")
    ap.add_argument("--out", required=True); ap.add_argument("--preset", choices=("vanilla", "dense", "ultra"), default="vanilla")
    ap.add_argument("--overrides", help="JSON map of surface to density_factor/spacing_factor")
    ap.add_argument("--surface-area", action="append", default=[], metavar="SURFACE=M2")
    ap.add_argument("--draw-radius", type=float, default=PROC_OBJECT_STREAM_RADIUS)
    ns = ap.parse_args(argv)
    areas = {}
    for item in ns.surface_area:
        try: k, v = item.split("=", 1); areas[k] = float(v)
        except Exception: ap.error(f"invalid --surface-area {item!r}; expected SURFACE=M2")
    out = Path(ns.out); out.mkdir(parents=True, exist_ok=True)
    proc = DataFile.read(ns.procobj, "procobj")
    plants = DataFile.read(ns.plants, "plants") if ns.plants else None
    manifest = transform(proc, plants, ns.preset, _load_json(ns.overrides), ns.draw_radius, surface_areas=areas)
    proc.write(out / "procobj.dat")
    if plants: plants.write(out / "plants.dat")
    (out / "saproc-manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2, sort_keys=True)); return 0

if __name__ == "__main__": raise SystemExit(main())
