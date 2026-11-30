#!/usr/bin/env python3
"""Build and run the C++ reference sky renderer, then encode PNG previews."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "previews"
OUT.mkdir(exist_ok=True)
binary = OUT / "reference_renderer"
compile_cmd = ["c++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Wshadow", "-Wconversion", "-Werror", str(ROOT / "tools/reference_renderer.cpp"), "-o", str(binary)]
subprocess.run(compile_cmd, check=True)
try:
    from PIL import Image
except ImportError:
    Image = None
for angle in (-8.0, 18.0, 52.0):
    stem = f"sky_sun_{int(angle):+d}deg"
    ppm = OUT / f"{stem}.ppm"
    subprocess.run([str(binary), str(angle), str(ppm)], check=True)
    if Image is not None:
        with Image.open(ppm) as image:
            image.save(OUT / f"{stem}.png")
    else:
        # PPM remains a portable fallback when Pillow is unavailable.
        print(f"Pillow unavailable; retained {ppm}")
print("previews written to", OUT)
