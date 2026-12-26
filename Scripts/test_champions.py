import unittest
try:
    from . import generate_champions as catalog
    from .test_network_match import compare_champion_awards
except ImportError:
    import generate_champions as catalog
    from test_network_match import compare_champion_awards


class ChampionCards(unittest.TestCase):
    def setUp(self):
        self.rows = catalog.read('abilities.json')
        self.fighters = catalog.read('fighters.json')
        self.unique = next(r for r in self.rows if r.get('heading','').startswith('Unique ability'))

    def test_index(self):
        self.assertEqual(catalog.generate(self.rows[::-1],self.fighters),catalog.OUT.read_text(encoding='utf-8'))

    def test_missing(self):
        self.rows.remove(self.unique)
        with self.assertRaises(ValueError):
            catalog.generate(self.rows,self.fighters)

    def test_duplicate(self):
        with self.assertRaises(ValueError):
            catalog.generate(self.rows+[self.unique],self.fighters)

    def test_foreign(self):
        self.unique['fighter_id']='OTHER'
        with self.assertRaises(ValueError):
            catalog.generate(self.rows,self.fighters)


class ChampionReplication(unittest.TestCase):
    def test_compare_latest_per_instance(self):
        host = "\n".join(
            f"[Champions] Authority Profile=KIN-01 Faction=1 Slot={slot} Side=0 Mask={mask}"
            for slot, mask in [(0, 1), (1, 8), (0, 5)]
        )
        guest = "\n".join(
            f"[Champions] Replicated Profile=KIN-01 Faction=1 Slot={slot} Side=0 Mask={mask}"
            for slot, mask in [(1, 8), (0, 5)]
        )
        self.assertEqual([row["mask"] for row in compare_champion_awards(host, guest)], [5, 8])
        with self.assertRaisesRegex(RuntimeError, "award mismatch"):
            compare_champion_awards(host, guest.replace("Mask=5", "Mask=1"))


if __name__ == '__main__':
    unittest.main()
