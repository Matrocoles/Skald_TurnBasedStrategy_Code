import unittest

if __package__:
    from .four_armies_budget import reduce_to_budget
    from .check_four_armies_relaunch import verify
    from .test_network_match import validate_army_identity
else:
    from four_armies_budget import reduce_to_budget
    from check_four_armies_relaunch import verify
    from test_network_match import validate_army_identity


class Readiness(unittest.TestCase):
    def test_final_pass_remeasured(self):
        values = iter([7200, 6700, 6550, 6300, 6000])
        ratios = []
        self.assertEqual(reduce_to_budget(6000, lambda: next(values), ratios.append)[-1], 6000)
        self.assertEqual(len(ratios), 4)

    def test_last_retry_accepted(self):
        values = iter([6100]*8 + [5999])
        ratios = []
        self.assertEqual(reduce_to_budget(6000, lambda: next(values), ratios.append)[-1], 5999)
        self.assertLess(ratios[-1], ratios[0])

    def test_unchanged_or_empty_rejected(self):
        for count in (0, 6001):
            ratios = []
            with self.assertRaises(ValueError):
                reduce_to_budget(6000, lambda: count, ratios.append)
            self.assertEqual(len(ratios), 8 if count else 0)

    def test_no_extra_decimation(self):
        self.assertEqual(reduce_to_budget(45000, lambda: 44999, self.fail), [44999])

    def test_both_seats(self):
        for n in (3,4):
            line = f'[NetworkMatch] MatchIdentity PlayerId=1 Faction={n}'
            validate_army_identity(line, n)
            for invalid in ('', line+'0', line+'\nFour Armies missing a mesh', line+'\n'+line[:-1]+'1'):
                with self.assertRaises(RuntimeError):
                    validate_army_identity(invalid, n)

    def test_relaunch_evidence(self):
        log = '\n'.join('[ArtifactStandalone] '+m for m in
                        ('Warband restored', 'Fate restored', 'Legend records matched Count=0', 'Postbattle custody restored'))
        self.assertEqual(verify('BattleRestore', log), [0])
        self.assertEqual(verify('BattleRestore', log.replace('Count=0','Count=2')), [2])
        for wrong in ('AtlasRestart', 'BattleSave'):
            with self.assertRaises(RuntimeError):
                verify(wrong, log)
        with self.assertRaises(RuntimeError):
            verify('BattleRestore', log.replace('Warband restored',''))


if __name__ == '__main__':
    unittest.main()
