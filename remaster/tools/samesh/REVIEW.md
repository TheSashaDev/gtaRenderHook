# Native simplifier review

## Scope

`samesh/native/samesh_native.cpp` is a dependency-free C++17 QEM edge-collapse
core exposed through `samesh_native.h`. `samesh/native.py` loads it optionally
through ctypes. The Python implementation remains available as the reference
backend and is selected with `backend='python'` or `SAMESH_BACKEND=python`.

## Semantics

Both paths initialize Garland--Heckbert plane quadrics, use conservative initial
boundary locking, preserve coincident UV/normal seams (position rounded to 7
decimals, UV to 6, normal to 5), reject local foldovers and normal flips, try
minimizer/endpoint/midpoint candidates in that order, remove degenerate collapsed
faces, compact vertices in index order, and stop at the exact requested target
when valid collapses exist. Native heap entries are versioned and ordered by
`(cost, edge key, version)`. Accumulation is `double`; ABI buffers are float32.

The public wrapper intentionally uses the Python early-return behavior when the
target is at least the input triangle count and for `fast=True`. This preserves
original degenerate faces in that no-op case. For reductions, native output can
choose a different equal-cost edge than Python because the Python heap's stable
internal edge id is not a public output contract; counts, constraints, and
surface error remain equivalent within numerical tolerance.

## Benchmarks

Measured on the supplied runner with `g++ -O2`, native shared library, and
float32 grid terrain with a small sinusoidal height field. These are true QEM
runs, not face sampling.

| Input → target | Native | Python reference |
|---|---:|---:|
| 12,800 → 6,400 | 0.046 s | 7.67 s (recorded baseline) |
| 51,200 → 10,000 | 0.349 s | 94.14 s (recorded baseline) |
| 99,458 → 10,000 | 0.935 s | did not finish in 300 s |
| 401,408 → 40,000 | 6.855 s | not run |

Timing varies with compiler and CPU. The requested 100k→10k native target is
under 3 seconds in this measurement.

## Tests

The Python suite passes with native loaded (16 tests) and with native unavailable
(Python reference, 14 tests plus one intentional native-test skip). The native
sanitizer unit test executes 500 random meshes and checks valid indices and no
degenerate output triangles. Differential tests cover terrain boundaries, seams,
target 0, target >= input, winding, and deterministic validity.

CMake was not executable in the supplied sandbox, so the CMake project was
syntax-reviewed but not configured there; g++ builds and the sanitizer unit test
were run successfully. The Windows CI script is intended for a Windows runner.
