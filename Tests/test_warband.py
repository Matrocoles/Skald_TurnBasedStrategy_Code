import unittest
from Scripts.test_network_match import verify_warband

TRACE = """[NetworkMatch] Warrior Id=A Site=2 Cost=3 Max=15 HP=7 Hurt=1 D10=4 Reroll=1 After=8 Kit=4
[NetworkMatch] Warrior Id=B Site=2 Cost=3 Max=15 HP=0 Hurt=1 D10=0 Reroll=0 After=0 Kit=0
[NetworkMatch] NeutralFinal Active=1 Turn=2 From=3 Source=1 To=2 Owner=1 Army=3 Neutral=0 Due=3
"""


class WarbandTrace(unittest.TestCase):
    def test_lower_replacement(self):
        self.assertEqual(verify_warband(TRACE, TRACE), dict(fighters=2, points=3, recovery=1, rerolls=1))

    def test_replication_disagreement(self):
        with self.assertRaises(RuntimeError):
            verify_warband(TRACE, TRACE.replace('Kit=4', 'Kit=2'))

    def test_matching_but_wrong(self):
        for old, new in [('Id=B', 'Id=A'), ('After=8', 'After=13'), ('D10=0', 'D10=2'),
                         ('Army=3', 'Army=6'), ('Kit=0', 'Kit=4'), ('Hurt=1', 'Hurt=0')]:
            bad = TRACE.replace(old, new)
            with self.subTest(new=new), self.assertRaises(RuntimeError):
                verify_warband(bad, bad)
