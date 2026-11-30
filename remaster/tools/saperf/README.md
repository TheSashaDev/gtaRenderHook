# saperf

`python -m saperf RUN.csv` prints average FPS, frame-time p50/p95/p99, 1% and 0.1% lows, and stutters. Pass two files for an A/B table whose delta is candidate minus baseline. `--plot result.png` emits an optional matplotlib plot. The default implementation uses only Python's standard library; matplotlib is optional.

Run tests with `PYTHONPATH=. python3 -m unittest discover -s tests -v` from this directory.
