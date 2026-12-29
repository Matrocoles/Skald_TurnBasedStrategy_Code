import tempfile
import unittest
from pathlib import Path

if __package__:
    from .diagnose_march_routes import diagnose
else:
    from diagnose_march_routes import diagnose


class RouteDiagnosis(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "case.route"
        self.grid = {(i, 0): {"region": i > 0, "height": z}
                     for i, z in enumerate((100, 250, 253))}

    def run_case(self, cost):
        self.path.write_text(f"SKALD1 3 3 0 4 -1 -1 -1 2\n337\n1 2 4\n0 1 {cost}\n")
        return diagnose(self.path, self.grid)

    def test_directed_cut(self):
        result = self.run_case(0)
        self.assertEqual(result["basin"], 2)
        self.assertEqual(result["cut"], [((0, 0), (1, 0), 0, 150)])
        self.assertEqual(result["zero"], 1)
        self.assertEqual(result["over"], 0)

    def test_budget_boundary(self):
        self.assertEqual(self.run_case(5)["over"], 1)
        with self.assertRaises(ValueError):
            self.run_case(4)

    def test_budget_aware_tape_retains_failed_flood_evidence(self):
        expected = self.run_case(5)
        self.path.write_text(self.path.read_text().replace("SKALD1", "SKALD2"))
        self.assertEqual(diagnose(self.path, self.grid), expected)

    def test_missing_callback(self):
        self.path.write_text("SKALD1 3 3 0 4 -1 -1 -1 2\n337\n1 2 1\n")
        with self.assertRaises(ValueError):
            diagnose(self.path, self.grid)
