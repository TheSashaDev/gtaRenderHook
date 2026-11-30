"""Frame telemetry CSV analysis with no mandatory third-party dependencies."""
import csv
import math
from pathlib import Path
from typing import Dict, List, Any

def _percentile(values: List[float], quantile: float) -> float:
    if not values:
        return 0.0
    ordered = sorted(values)
    index = max(0, min(len(ordered) - 1, math.ceil(quantile * len(ordered)) - 1))
    return ordered[index]

def load_csv(path: str) -> Dict[str, Any]:
    with Path(path).open(newline="") as handle:
        rows = list(csv.DictReader(handle))
    times = [float(row["frame_ms"]) for row in rows if float(row["frame_ms"]) > 0.0 and math.isfinite(float(row["frame_ms"]))]
    return {"path": path, "rows": rows, "times": times, "stats": stats(times, rows)}

def stats(times: List[float], rows=None) -> Dict[str, float]:
    if not times:
        return {"samples": 0, "avg_frame_ms": 0.0, "avg_fps": 0.0, "p50_frame_ms": 0.0, "p95_frame_ms": 0.0, "p99_frame_ms": 0.0, "one_percent_low_fps": 0.0, "point_one_percent_low_fps": 0.0, "stutter_count": 0}
    average = sum(times) / len(times)
    p50 = _percentile(times, 0.50)
    p95 = _percentile(times, 0.95)
    p99 = _percentile(times, 0.99)
    p999 = _percentile(times, 0.999)
    if rows is not None and rows and "stutter" in rows[0]:
        stutter = sum(int(row.get("stutter", "0") or 0) != 0 for row in rows)
    else:
        stutter = 0
        for index, value in enumerate(times):
            rolling = times[max(0, index - 31): index + 1]
            if value > 2.0 * _percentile(rolling, 0.50):
                stutter += 1
    return {"samples": len(times), "avg_frame_ms": average, "avg_fps": 1000.0 / average, "p50_frame_ms": p50, "p95_frame_ms": p95, "p99_frame_ms": p99, "one_percent_low_fps": 1000.0 / p99 if p99 else 0.0, "point_one_percent_low_fps": 1000.0 / p999 if p999 else 0.0, "stutter_count": stutter}

def delta(before: Dict[str, float], after: Dict[str, float]) -> Dict[str, float]:
    keys = ("avg_fps", "one_percent_low_fps", "point_one_percent_low_fps", "stutter_count", "avg_frame_ms", "p95_frame_ms", "p99_frame_ms")
    return {key: after[key] - before[key] for key in keys}

def format_report(label: str, result: Dict[str, Any]) -> str:
    value = result["stats"]
    return (f"{label}: samples={value['samples']} avg_fps={value['avg_fps']:.3f} "
            f"avg_frame_ms={value['avg_frame_ms']:.3f} p50={value['p50_frame_ms']:.3f}ms "
            f"p95={value['p95_frame_ms']:.3f}ms p99={value['p99_frame_ms']:.3f}ms "
            f"1%_low={value['one_percent_low_fps']:.3f}fps "
            f"0.1%_low={value['point_one_percent_low_fps']:.3f}fps stutters={value['stutter_count']}")
