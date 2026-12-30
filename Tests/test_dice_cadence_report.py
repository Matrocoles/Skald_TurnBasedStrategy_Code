import unittest
from Scripts.dice_cadence_report import report


def sample(i, seed, recovery=False):
    mode = "Recovery" if recovery else "Physical"
    return (f"[DiceFairness] Id={i} Mode={mode} Faces={i%6+1} Retries=0\n"
            f"[DiceCadence] Id={i} Hz=30 Seed={seed} N=1 Poses={int(not recovery)}\n")


class CadenceTests(unittest.TestCase):
    def test_controller_echoes_do_not_inflate_recoveries(self):
        raw = sample(1, 3, True)
        echo = "".join("LogAutomationController: " + row + "\n" for row in raw.splitlines())
        self.assertEqual(report(raw+echo)["frequencies"]["30"]["throws"], 1)
        with self.assertRaises(ValueError):
            report(raw+raw)

    def test_repeated_seeds_and_recovery_excluded_from_independent_check(self):
        source = "".join(sample(i, i) for i in range(30))
        self.assertEqual(report(source)["single_die_screen"]["chi_squared"], 0)
        self.assertNotIn("single_die_screen", report(source + sample(31, 1)))
        self.assertNotIn("single_die_screen", report(source + sample(31, 31, True)))

    def test_partial_and_invalid_samples_rejected(self):
        with self.assertRaises(ValueError):
            report(sample(1, 2).splitlines()[0])
        with self.assertRaises(ValueError):
            report(sample(1, 2).replace("Faces=2", "Faces=0"))
