import unittest
from Scripts.test_network_match import verify_engineering


class EngineeringTrace(unittest.TestCase):
    def setUp(self):
        inventory = "[NetworkMatch] Stores 1:2:0:1,1:3:9:1,2:5:0:1,2:6:9:1\n"
        self.logs = ["[NetworkMatch] Works Player=1 From=1 To=2 Gate=3\n" + inventory,
                     "[NetworkMatch] Works Player=2 From=4 To=5 Gate=6\n" + inventory]

    def test_agreement(self):
        self.assertEqual(len(verify_engineering(self.logs, {1, 2})), 4)

    def test_corruption(self):
        for old, new in [("To=5", "To=4"), ("2:5:0:1", "2:4:0:1"),
                         ("2:5:0:1", "2:5:0:2"), ("Player=2", "Player=1"),
                         ("Stores", "Missing")]:
            with self.subTest(new=new), self.assertRaises(RuntimeError):
                verify_engineering([self.logs[0], self.logs[1].replace(old, new)], {1, 2})

    def test_shared_duplication(self):
        with self.assertRaises(RuntimeError):
            verify_engineering([s.replace("1:2:0:1", "1:2:0:1,1:1:0:1") for s in self.logs], {1, 2})
