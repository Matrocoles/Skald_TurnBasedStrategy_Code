import unittest
from Scripts.test_network_match import verify_artifacts


class ArtifactTrace(unittest.TestCase):
    def setUp(self):
        board = "[NetworkMatch] Artifacts 1:8:1:2:1:0,2:7:2:2:1:0\n"
        self.logs = ["[NetworkMatch] Search Player=1 Site=8 Mask=1 Miss=2 Rerolls=0\n" + board,
                     "[NetworkMatch] Search Player=2 Site=7 Mask=2 Miss=3 Rerolls=1\n" + board]

    def test_both_orders(self):
        for logs in [self.logs, self.logs[::-1]]:
            self.assertEqual(verify_artifacts(logs, {1, 2}), ["1:8:1:2:1:0", "2:7:2:2:1:0"])

    def test_bad_evidence(self):
        for old, new in [("Rerolls=1", "Rerolls=0"), ("Mask=2", "Mask=1"), ("Site=7", "Site=8"),
                         ("2:7:2:2:1:0", "2:7:2:1:1:0"), ("Player=2", "Player=3")]:
            with self.subTest(old=old), self.assertRaises(RuntimeError):
                verify_artifacts([self.logs[0], self.logs[1].replace(old, new)], {1, 2})
