import csv
import io
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from saperf.core import load_csv, stats
from saperf.cli import main

class TestSaperf(unittest.TestCase):
    def make_csv(self, values, stutters=None):
        handle = tempfile.NamedTemporaryFile(mode="w", suffix=".csv", delete=False, newline="")
        writer = csv.writer(handle); writer.writerow(("frame", "timestamp_us", "frame_ms", "stutter"))
        for index, value in enumerate(values): writer.writerow((index, index * 10000, value, 1 if stutters and index in stutters else 0))
        handle.close(); self.addCleanup(lambda: Path(handle.name).unlink(missing_ok=True)); return handle.name
    def test_correct_low_fps_and_stutter_column(self):
        path = self.make_csv([30.0 if index in range(500, 901, 40) else 10.0 for index in range(1000)], set(range(500, 901, 40)))
        result = load_csv(path)["stats"]
        self.assertAlmostEqual(result["avg_fps"], 1000.0 / ((9890.0 + 330.0) / 1000.0))
        self.assertAlmostEqual(result["one_percent_low_fps"], 1000.0 / 30.0)
        self.assertAlmostEqual(result["point_one_percent_low_fps"], 1000.0 / 30.0)
        self.assertEqual(result["stutter_count"], 11)
    def test_cli_ab(self):
        left = self.make_csv([10.0, 10.0]); right = self.make_csv([8.0, 8.0])
        output = io.StringIO()
        with redirect_stdout(output): main([left, right])
        self.assertIn("A/B delta", output.getvalue()); self.assertIn("avg_fps", output.getvalue())
    def test_empty(self):
        self.assertEqual(stats([])["samples"], 0)
