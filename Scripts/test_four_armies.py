import csv
import json
import unittest
try:
    from . import generate_four_armies as catalog
except ImportError:
    import generate_four_armies as catalog


class RosterTests(unittest.TestCase):
    def setUp(self):
        folder = catalog.DOC
        self.entries = json.loads((folder / 'SKALD_CANONICAL_DATA/fighters.json').read_text(encoding='utf-8-sig'))['entries']
        with (folder / 'U02-8-1-FighterInventory.csv').open(encoding='utf-8-sig', newline='') as f:
            self.models = list(csv.DictReader(f))

    def test_reproducible(self):
        self.assertEqual(catalog.generate(self.entries[::-1], self.models[::-1]), catalog.OUT.read_text(encoding='utf-8'))

    def test_identity_errors(self):
        for field in ('sha256', 'id', 'canonical_name', 'unreal_asset'):
            with self.subTest(field=field), self.assertRaises(ValueError):
                catalog.generate(self.entries, [dict(self.models[0], **{field: self.models[1][field]}), *self.models[1:]])

    def test_wrong_cost(self):
        self.entries[0]['normalized_core_statistics']['cost'] += 1
        with self.assertRaises(ValueError):
            catalog.generate(self.entries, self.models)

    def test_both_table_layouts(self):
        for key, expected in [('KIN-03', [3,2,12,2,3,True]), ('RUN-03', [4,2,13,2,3,True]),
                              ('IRN-09', [6,3,2,4,7,False]), ('RUN-09', [6,4,2,2,5,False])]:
            entry = next(f for f in self.entries if f['id'] == key)
            self.assertEqual(catalog.primary(entry['printed_statistics'][4:]), expected)


if __name__ == '__main__':
    unittest.main()
