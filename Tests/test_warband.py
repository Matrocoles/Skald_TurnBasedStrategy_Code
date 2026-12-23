import unittest
from Scripts.test_network_match import verify_warband, verify_chain, verify_withdrawal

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


CHAIN = """[NetworkMatch] NaturalStart Revolt=1 Neutral=0 From=9 To=9 Sent=5 Defence=10
[NetworkMatch] NaturalStart Revolt=0 Neutral=1 From=1 To=2 Sent=6 Defence=3
[NetworkMatch] ChainOrder From=2 To=3 Sent=4 Held=A Army=6
[NetworkMatch] ChainExpected Id=B Profile=Twin HP=7 Cost=2 Kit=4
[NetworkMatch] ChainExpected Id=C Profile=Twin HP=5 Cost=2 Kit=0
[NetworkMatch] NaturalStart Revolt=0 Neutral=0 From=2 To=3 Sent=4 Defence=1
[NetworkMatch] ChainMarch Id=B Profile=Twin HP=7 Cost=2 Kit=4
[NetworkMatch] ChainMarch Id=C Profile=Twin HP=5 Cost=2 Kit=0
[NetworkMatch] Dice RollId=Third Values=2,5
[NetworkMatch] ChainSurvivor Id=A Site=2 HP=12 Cost=2 Kit=0
[NetworkMatch] ChainSurvivor Id=B Site=3 HP=4 Cost=2 Kit=4
[NetworkMatch] ChainPublicState agreed
[NetworkMatch] ChainFinal From=2 To=3 Source=2 Army=2 Turn=2
"""

class ChainEvidenceTest(unittest.TestCase):
    def test_valid_chain(self):
        self.assertEqual(verify_chain(CHAIN, CHAIN)["fighters"], 2)

    def test_reject_disagreement_and_resurrection(self):
        for bad in (
            CHAIN.replace("ChainMarch Id=B Profile=Twin HP=7", "ChainMarch Id=B Profile=Twin HP=12"),
            CHAIN.replace("ChainSurvivor Id=B", "ChainSurvivor Id=D"),
            CHAIN.replace("ChainSurvivor Id=A", "ChainSurvivor Id=B"),
            CHAIN.replace("Source=2 Army=2", "Source=2 Army=4"),
            CHAIN.replace("Values=2,5", "Values=2,6"),
        ):
            with self.assertRaises(RuntimeError):
                verify_chain(CHAIN, bad)

class WithdrawalTrace(unittest.TestCase):
    def test_reconciliation_and_rejection(self):
        evidence = """[NetworkMatch] ChainOrder From=2 To=3 Sent=12 Held=A Army=13
[NetworkMatch] RefugeSelection Player=2 Site=8 Choices=2
[NetworkMatch] WithdrawalWarrior Id=B Site=2 Cost=5 HP=3 Max=10 First=2 Replacement=0 Withdrew=1 Kit=4
[NetworkMatch] WithdrawalWarrior Id=C Site=3 Cost=4 HP=8 Max=10 First=0 Replacement=0 Withdrew=0 Kit=0
[NetworkMatch] WithdrawalWarrior Id=D Site=3 Cost=3 HP=0 Max=10 First=0 Replacement=0 Withdrew=0 Kit=0
[NetworkMatch] ChainFinal From=2 To=3 Source=6 Army=4 Turn=2
"""
        peer=evidence.replace("[NetworkMatch] RefugeSelection Player=2 Site=8 Choices=2\n","")
        authority=evidence+"[Withdrawal] Attack=1 Cost=5 Total=5 Capacity=12 Site=2\n[Withdrawal] Attack=0 Cost=2 Total=2 Capacity=20 Site=8\n"
        self.assertEqual(verify_withdrawal(authority, peer)["dead"],3)
        for bad in (authority.replace("Source=6","Source=5"), authority.replace("Capacity=20","Capacity=1"),
                    authority.replace("Site=8\n","Site=9\n"), authority+"[Withdrawal] Attack=1 Cost=5 Total=10 Capacity=12 Site=2\n"):
            with self.assertRaises(RuntimeError):
                verify_withdrawal(bad,peer)
