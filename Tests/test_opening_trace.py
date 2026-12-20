import unittest
from Scripts.verify_tabletop_opening import verify


def fixture():
    rows = ["deal 42 3 7", "choice 0 7 3 2 5"]
    for index in range(14):
        for side in [3, 7]:
            rows.append(f"batch {side} {side} {5 if index < 13 else 4} {max(64-index*5,0)}")
    rows.extend(["totals 3 21 3 120 30", "totals 7 21 3 120 30", "choice 1 3 7 6 1", "start 7"])
    return ["[LogTemp] SKALD_OPEN " + row for row in rows]


class OpeningTrace(unittest.TestCase):
    def test_handoff(self):
        self.assertEqual(verify(fixture()), (28, 7))

    def test_unequal_batches(self):
        rows = fixture()
        rows[-5] = rows[-5].replace("4 0", "1 3")
        rows.insert(-4, "[LogTemp] SKALD_OPEN batch 7 8 3 0")
        self.assertEqual(verify(rows), (29, 7))

    def test_reject(self):
        for i, wrong in [(0,"deal 43 3 7"),(1,"choice 0 7 3 4 4"),(2,"batch 7 3 5 64"),
                         (3,"batch 7 7 6 63"),(-4,"totals 3 21 3 120 29"),
                         (-2,"choice 1 7 3 6 1"),(-1,"start 3")]:
            rows = fixture()
            rows[i] = "SKALD_OPEN " + wrong
            with self.assertRaises(ValueError):
                verify(rows)
        with self.assertRaises(ValueError):
            verify(fixture()[:-1])
