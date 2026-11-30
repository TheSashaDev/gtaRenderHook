import pathlib, sys, unittest
sys.path.insert(0, str(pathlib.Path(__file__).parents[1]))
from saproc import DataFile, transform
PROC = "# heading\n\nGRASS P_GRASSMID1 4.0 60 0 360 0.8 1.2 0.9 1.1 -0.1 0.2 1 0\n; odd unknown line\n"
PLANTS = "; header\nGRASS 0 2 10 1 255 200 100 255 4 255 1.0 1.0 0.1 0.2 0.3 0.4 0.25\n;the end\n"
class RoundTrip(unittest.TestCase):
    def test_roundtrip_untouched(self):
        self.assertEqual(DataFile.parse(PROC, "procobj").write_text(), PROC)
        self.assertEqual(DataFile.parse(PLANTS, "plants").write_text(), PLANTS)
    def test_transform_and_expected(self):
        p = DataFile.parse(PROC, "procobj"); g = DataFile.parse(PLANTS, "plants")
        m = transform(p, g, "dense", surface_areas={"GRASS": 400.0})
        self.assertAlmostEqual(m["estimated_objects"], 50.0)
        self.assertAlmostEqual(p.records[2].fields["spacing"], 4 / 2**0.5)
        self.assertEqual(g.records[1].fields["density"], 0.5)
        self.assertIn("# heading\n", p.write_text()); self.assertIn("; odd unknown line\n", p.write_text())
    def test_refuse_pool_overflow(self):
        p = DataFile.parse("GRASS P 1 80 0 0 1 1 1 1 0 0 0 0\n", "procobj")
        with self.assertRaisesRegex(ValueError, "exceeds"):
            transform(p, None, "ultra", surface_areas={"GRASS": 151.0})
