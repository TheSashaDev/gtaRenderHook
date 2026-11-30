import argparse
from .core import load_csv, format_report, delta

def main(argv=None):
    parser = argparse.ArgumentParser(prog="saperf", description="Analyze satelem frame CSV files")
    parser.add_argument("csv", nargs="+", help="one baseline CSV or baseline and candidate CSV")
    parser.add_argument("--plot", metavar="PNG", help="write an optional frame-time plot (requires matplotlib)")
    args = parser.parse_args(argv)
    if len(args.csv) > 2:
        parser.error("at most two CSV files are accepted")
    results = [load_csv(path) for path in args.csv]
    for index, result in enumerate(results):
        print(format_report("baseline" if index == 0 and len(results) == 2 else "candidate" if index else "run", result))
    if len(results) == 2:
        d = delta(results[0]["stats"], results[1]["stats"])
        print("\nA/B delta (candidate - baseline)")
        print("metric                     baseline       candidate          delta")
        for key in ("avg_fps", "one_percent_low_fps", "point_one_percent_low_fps", "stutter_count", "avg_frame_ms", "p95_frame_ms", "p99_frame_ms"):
            left = results[0]["stats"][key]; right = results[1]["stats"][key]
            print(f"{key:26s} {left:12.3f} {right:15.3f} {d[key]:14.3f}")
    if args.plot:
        try:
            import matplotlib.pyplot as plot
        except ImportError as error:
            parser.error(f"--plot requires matplotlib: {error}")
        for result in results:
            plot.plot([float(row["frame"]) for row in result["rows"]], [float(row["frame_ms"]) for row in result["rows"]], label=result["path"])
        plot.xlabel("frame"); plot.ylabel("frame time (ms)"); plot.grid(True, alpha=0.25); plot.legend(); plot.tight_layout(); plot.savefig(args.plot, dpi=140)
    return 0
