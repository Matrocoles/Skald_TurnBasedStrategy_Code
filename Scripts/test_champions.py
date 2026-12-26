import unittest
try:
    from . import generate_champions as catalog
except ImportError:
    import generate_champions as catalog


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


if __name__ == '__main__':
    unittest.main()
