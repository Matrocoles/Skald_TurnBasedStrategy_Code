import unittest
from Scripts.test_network_match import verify_tactical_artifacts


class TacticalArtifacts(unittest.TestCase):
    def test_carrier_capture(self):
        evidence = ("[NetworkMatch] Carrier Site=17 Slot=2 Mask=32\n"
                    "[NetworkMatch] Captured Site=17 Owner=5 Mask=32\n")
        expected = dict(To=17, Owner=5)
        self.assertEqual(verify_tactical_artifacts([evidence]*2, expected)["carrier"], (17, 2, 32))
        for invalid in ["", evidence*2, evidence.replace("Slot=2", "Slot=1"),
                        evidence.replace("Mask=32", "Mask=4"), evidence.replace("Owner=5", "Owner=8")]:
            with self.assertRaises(RuntimeError):
                verify_tactical_artifacts([evidence, invalid], expected)

    def test_delivery(self):
        final = ("[NetworkMatch] Delivery Player=3 Site=5 Mask=2\n"
                 "[NetworkMatch] Delivery Player=7 Site=9 Mask=1\n")
        host = "[NetworkMatch] Works Player=3 From=2 To=5 Gate=6\n" + final
        client = "[NetworkMatch] Works Player=7 From=4 To=9 Gate=1\n" + final
        self.assertEqual(verify_tactical_artifacts([host, client]), [(3, 5, 2), (7, 9, 1)])
        for invalid in [client.replace("Site=9", "Site=4"), client.replace("Mask=1", "Mask=2"), client+final]:
            with self.assertRaises(RuntimeError):
                verify_tactical_artifacts([host, invalid])
