import unittest
from Scripts.dice_recovery_audit import compare_peers, summarize


class RecoveryAudit(unittest.TestCase):
    def test_peer_evidence_needs_unique_ordered_d6_results(self):
        a = "[NetworkMatch] Dice RollId=AB Values=1,5"
        b = "[NetworkMatch] Dice RollId=CD Values=3"
        self.assertTrue(compare_peers([a, b], [a, b])["ordered_agreement"])
        for host, client in [([], []), ([a, a], [a, a]), ([a, b], [b, a]),
                             ([a, b], [a]), ([a, b+"0"], [a, b+"0"])]:
            self.assertFalse(compare_peers(host, client)["ordered_agreement"])
        difference = compare_peers([a, b], [a.replace("1,5", "5,1")])
        self.assertEqual(difference["different_faces"], ["AB"])
        self.assertEqual(difference["host_only"], ["CD"])

    def test_automation_warning_echo_is_not_another_throw(self):
        event = "LogSkaldDice: Warning: Dice roll AB rethrowing 2 dice (timeout=1 retry=1)"
        result = summarize([event, "LogAutomationController: Warning: " + event + " [log]"])
        self.assertEqual(result["retry_events_by_timeout"], {"1": 1})

    def test_network_and_numeric_do_not_count_as_recovery(self):
        result = summarize(["LogTemp: [NetworkMatch] Dice RollId=AB Values=2,5",
                            "LogSkaldDice: Dice roll AB started: dice=2 physical=0",
                            "LogSkaldDice: Dice roll AB submitted: dice=2 allPhysical=0"])
        self.assertEqual((result["submissions"], result["recoveries"]), (1, 0))

    def test_legacy_and_partial(self):
        result = summarize(["LogSkaldDice: Warning: Dice roll AB exhausted physical recovery",
                            "LogSkaldDice: Dice roll AB submitted: dice=1 allPhysical=0",
                            "LogSkaldDice: Dice roll CD started: dice=1 physical=1"])
        self.assertEqual(result["recovery_ids"], ["AB"])
        self.assertEqual(result["incomplete_ids"], ["CD"])

    def test_multiple_dice_one_submission(self):
        trace = "LogSkaldDice: [DiceDecision] Id=AB Attempt=3 Action=Fallback Reason=Escaped Index="
        result = summarize([trace + "0", trace + "1", trace + "1",
                            "LogSkaldDice: Dice roll AB started: dice=2 physical=1",
                            "LogSkaldDice: Dice roll AB submitted: dice=2 allPhysical=0"])
        self.assertEqual(result["unresolved_die_events"], {"Fallback/Escaped": 2})
        self.assertEqual(result["recoveries"], 1)

    def test_successful_retry(self):
        result = summarize(["LogSkaldDice: Warning: Dice roll AB rethrowing 1 dice (timeout=1 retry=1)",
                            "LogSkaldDice: Dice roll AB submitted: dice=1 allPhysical=1"])
        self.assertEqual(result["retry_events_by_timeout"], {"1": 1})
        self.assertEqual(result["physical"], 1)
        self.assertEqual(result["recoveries"], 0)
