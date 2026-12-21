import unittest
from Scripts.test_network_match import verify_continuity


def peer(faction):
    lines = [f"MatchIdentity PlayerId={faction} Faction={faction}"]
    for number, start in enumerate(("Revolt=1 Neutral=0 From=1 To=1 Sent=5 Defence=10",
                                    "Revolt=0 Neutral=1 From=3 To=2 Sent=6 Defence=3")):
        lines.extend([f"NaturalStart {start}", "BattleRound Round=1", f"Dice RollId={number} Values=3,4", "TacticalAttackStarted attack",
                      "BattleReturned Source=3", f"RevoltBattleReturned Faction={faction} Phase={7 if number == 0 else 2}"])
        if number == 0:
            lines.extend(["RevoltFinal Owner=1 Grant=6 Neutral=1", "RevoltPublicState Active=1 Turn=2"])
    lines.extend(["NeutralPublicState Active=1 Turn=2",
                  "NeutralFinal Active=1 Turn=2 From=3 Source=1 To=2 Owner=1 Army=4 Neutral=0 Due=3"])
    return "".join(f"[NetworkMatch] {line}\n" for line in lines)


HOST = """[NetworkMatch] RevoltSeed Owner=1 Regular=2 Capital=1 Loyal=4
[RevoltPools] GuardLost=3 RegularLost=0 GuardLeft=7 RegularLeft=0
[CampaignResolution] Site=1 Before=10 Sent=5 AttackLeft=0 DefenceLeft=7 Owner=1 Army=7
[CampaignResolution] Site=2 Before=7 Sent=6 AttackLeft=4 DefenceLeft=0 Owner=1 Army=4
""" + peer(1)
CLIENT = peer(2)


class NaturalRevolts(unittest.TestCase):
    def test_conquest(self):
        self.assertEqual(verify_continuity(HOST, CLIENT)["rolls"], [1, 1])

    def test_phase_replication_latency(self):
        self.assertEqual(verify_continuity(HOST, CLIENT.replace("Phase=7", "Phase=1"))["rolls"], [1, 1])
        with self.assertRaises(RuntimeError):
            verify_continuity(HOST, CLIENT.replace("Phase=7", "Phase=2"))
        with self.assertRaises(RuntimeError):
            verify_continuity(HOST, CLIENT.replace("RevoltFinal Owner=1 Grant=6", "RevoltFinal Owner=1 Grant=7"))

    def test_reject_desync(self):
        for before, after in [("Values=3", "Values=2"), ("Returned Faction=2", "Returned Faction=1"),
                              ("NeutralPublicState Active=1", "NeutralPublicState Active=2"),
                              ("BattleRound", "MissingRound")]:
            with self.subTest(before=before), self.assertRaises(RuntimeError):
                verify_continuity(HOST, CLIENT.replace(before, after))

    def test_reject_invalid_shared_outcomes(self):
        for before, after in [("Due=3", "Due=0"), ("Source=1", "Source=7"), ("Defence=3", "Defence=0"),
                              ("RollId=1", "RollId=0"), ("Army=7", "Army=8"), ("GuardLeft=7", "GuardLeft=0"),
                              ("TacticalAttackStarted", "NoAttack"),
                              ("BattleRound", "ForcedBattleEnd\n[NetworkMatch] BattleRound")]:
            with self.subTest(before=before), self.assertRaises(RuntimeError):
                verify_continuity(HOST.replace(before, after), CLIENT.replace(before, after))
