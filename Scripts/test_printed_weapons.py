import copy
import json
import unittest
if __package__:
    from . import generate_weapon_profiles as data
else:
    import generate_weapon_profiles as data


class PrintedWeaponTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        path = data.ROOT / 'docs/SkaldUnification/SKALD_CANONICAL_DATA/fighters.json'
        cls.rows = json.loads(path.read_text(encoding='utf-8-sig'))['entries']

    def test_reproducible(self):
        self.assertEqual(data.generate(self.rows[::-1]), data.OUT.read_text(encoding='utf-8'))

    def test_bad_inputs(self):
        for rows in (self.rows[:-1], self.rows[:-1] + self.rows[:1]):
            with self.assertRaises(ValueError):
                data.generate(rows)
        rows = copy.deepcopy(self.rows)
        card = next(e for e in rows if e['id']=='RUN-03')
        card['printed_statistics'].pop()
        with self.assertRaises(ValueError):
            data.generate(rows)

    def test_all_dual_profiles(self):
        expected = {
            'KIN-03': (3,12,3,1,2), 'IRN-03': (3,12,3,1,3),
            'RUN-03': (3,13,3,1,2), 'OME-03': (3,15,3,1,2),
            'KIN-07': (2,6,3,2,3), 'IRN-07': (2,6,4,2,3),
            'RUN-07': (2,6,3,2,3), 'OME-07': (2,7,3,2,3),
        }
        for card in self.rows:
            if card['id'] in expected:
                main, side = data.attacks(card['printed_statistics'][4:])
                lo, hi, power, wound, crit = expected.pop(card['id'])
                self.assertEqual(main[3], f'{lo}–{hi} in')
                self.assertEqual(side[1:], (str(power),'2','1 in',f'{wound}/{crit}'))
        self.assertFalse(expected)


if __name__ == '__main__':
    unittest.main()
