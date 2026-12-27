import itertools
import re
import unittest
from pathlib import Path

if __package__:
    from . import test_network_match as trial
else:
    import test_network_match as trial


class Trials(unittest.TestCase):
    def test_six_pairs_both_orders(self):
        seats = set(itertools.permutations(range(1, 5), 2))
        self.assertEqual(set(trial.TRIAL_PAIRS.values()), seats)
        for pair, (a, b) in trial.TRIAL_PAIRS.items():
            self.assertEqual(trial.trial_switches(pair), [f"-SkaldTrialHost={a}", f"-SkaldTrialGuest={b}"])

    def test_all_profiles_match_catalog(self):
        catalog = Path(__file__).resolve().parents[1] / "Source/Skald/ChampionCards.inl"
        ids = set(re.findall(r'^\{"([A-Z]{3}-\d\d)"', catalog.read_text(encoding="utf-8"), re.M))
        self.assertEqual(len(ids), 44)
        for first, second in (("kingsworn-ironfist", ("KIN", "IRN")),
                              ("runebound-omenwood", ("RUN", "OME"))):
            for n in range(1, 12):
                profiles = [f"{prefix}-{n:02d}" for prefix in second]
                self.assertTrue(set(profiles) <= ids)
                self.assertEqual(trial.trial_profiles(first, profiles),
                                 [f"-SkaldTrialA={profiles[0]}", f"-SkaldTrialB={profiles[1]}"])

    def test_reject_cross_faction_and_bad_profiles(self):
        for bad in ("OME-04", "RUN-00", "RUN-12", "RUN-01 -extra"):
            with self.assertRaises(ValueError):
                trial.trial_profiles("runebound-omenwood", [bad, "OME-01"])

    def test_seat_evidence(self):
        a = "[NetworkMatch] TrialPawn Friendly=1 Profile=KIN-01\n"
        b = "[NetworkMatch] TrialPawn Friendly=0 Profile=OME-02\n"
        trial.verify_trial_pawns(a+b, "KIN-01", "OME-02")
        for invalid in (a, b, "", a+b+a.replace("KIN-01", "KIN-02")):
            with self.assertRaises(RuntimeError):
                trial.verify_trial_pawns(invalid, "KIN-01", "OME-02")

    def test_diagnostics(self):
        row = "[TrialRoute] Driver=0 From=X=0 Y=1 Goals=2 Before=100 After=-1 Accessible=1 Checked=1\n"
        report = trial.route_evidence(row * 36 + "[TrialRoute] Driver=1")
        self.assertEqual(report["count"], 36)
        self.assertEqual(len(report["recent"]), 32)
        self.assertEqual(report["recent"][0]["actor"], "AI")
        self.assertEqual(report["recent"][0]["reason"], "all improving destinations rejected")
        self.assertEqual(trial.route_evidence(row.replace("Before=100", "Before=-1"))["recent"][0]["reason"],
                         "no connected route within step limit")


if __name__ == "__main__":
    unittest.main()
