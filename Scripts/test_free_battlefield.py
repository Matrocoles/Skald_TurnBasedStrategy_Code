import unittest

try:
    from .check_free_battlefield import check
except ImportError:
    from check_free_battlefield import check


class FreeMarchEvidence(unittest.TestCase):
    def setUp(self):
        states = """[FreeMarch] Peer=SEAT Board=A Revision=0 Centre=-35,-40 AP=2 Trail=0
[FreeMarch] Peer=SEAT Board=A Revision=1 Centre=1.118800000,8.158400000 AP=1 Trail=2
[FreeMarch] Peer=SEAT Board=A Revision=2 Centre=1.118800000,-52.000000000 AP=0 Trail=8
"""
        self.host = states.replace("SEAT", "256") + """[FreeMarch] Request=0 Owner=257 Caller=256 Accepted=0 MM=0
[FreeMarch] Request=0 Owner=257 Caller=257 Accepted=1 MM=60.198
[FreeMarch] Request=0 Owner=257 Caller=257 Accepted=0 MM=0
[FreeMarch] Request=1 Owner=257 Caller=257 Accepted=1 MM=65.86
"""
        self.guest = states.replace("SEAT", "257") + """[FreeMarch] Preview=60.198 Legal=1 Own=1
[FreeMarch] Preview=65.86 Legal=1 Own=1
"""

    def test_pair(self):
        check(self.host, self.guest)

    def test_bad_receipts(self):
        for before, after in (("Accepted=0", "Accepted=1"), ("Caller=256", "Caller=257"),
                              ("MM=65.86", "MM=60.0"), ("AP=1", "AP=2")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                check(self.host.replace(before, after), self.guest)

    def test_stale_or_diverging_guest(self):
        for before, after in (("Board=A", "Board=B"), ("Trail=8", "Trail=2"),
                              ("1.1188", "1.1189"), ("Preview=60.198", "Preview=60.2")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                check(self.host, self.guest.replace(before, after))
