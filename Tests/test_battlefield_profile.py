import io
from pathlib import Path
import unittest

from Scripts.battlefield_profile import attacks, samples
from Scripts.test_network_match import verify_preparation


class RuntimeProfileTests(unittest.TestCase):
    def test_do_not_count_unknown_budget_or_empty_timing(self):
        result = samples("[RuntimeProfile] Window=1 Stage=Travel Map=Root Site=5 Local=-1 Budget=-1 Pool=0 Over=0",
                         io.StringIO("window,interval_ms,game_ms,render_ms,gpu_ms\n1,40,7,10,0\n2,20,1,2,1\n"))
        self.assertEqual(result["unmatched_frames"], 1)
        stage = result["stages"]["Travel/Root/5"]
        self.assertNotIn("above_budget", stage)
        self.assertNotIn("gpu_ms", stage)
        self.assertEqual(stage["interval_ms"]["p95"], 40)

    def test_correlate_per_activation_and_peer(self):
        tag = "[AttackRequest] "
        host = tag+"Send Id=1 Stamp=A Slot=2 Target=3\n"+tag+"Authority Id=1 Stamp=A Slot=2 Target=3 Status=Accepted\n"
        host += tag+"Ack Id=1 Status=Accepted\n"+tag+"Authority Id=1 Stamp=B Slot=2 Target=3 Status=Presenting\n"
        guest = tag+"Send Id=1 Stamp=B Slot=2 Target=3\n"+tag+"Ack Id=1 Status=Presenting\n"+tag+"Ack Id=1 Status=Ready"
        result = attacks(host, guest)
        self.assertEqual(result["missing_authority"], 0)
        self.assertEqual(result["client"]["extra"], 0)
        self.assertEqual(result["receipts"]["Accepted"], 1)
        self.assertEqual(attacks(host, guest.splitlines()[0])["client"]["missing"], 1)
        self.assertEqual(attacks(host, guest.replace("Stamp=B", "Stamp=C"))["missing_authority"], 1)

    def test_wrong_receipt_status_and_remaining_actions(self):
        server = "[AttackRequest] Authority Id=5 Stamp=Z Slot=1 Target=0 Status=Accepted AP=0"
        guest = ("[AttackRequest] Send Id=5 Stamp=Z Slot=1 Target=0 AP=1\n"
                 "[AttackRequest] Ack Id=5 Status=Accepted AP=0")
        self.assertEqual(attacks(server, guest)["client"]["compared"], 1)
        self.assertEqual(attacks(server, guest)["client"]["mismatched"], 0)
        for wrong in (guest.replace("Accepted", "Inactive"), guest.replace("AP=0", "AP=1")):
            self.assertEqual(attacks(server, wrong)["client"]["mismatched"], 1)

    def test_preflight_requires_all_maps_and_writable_private_cache(self):
        path = Path("PrivateCache").resolve()
        log = f"Using data cache path {path}: Writable\nSuccess - 0 error(s)\n"
        for name in ("L_PersistentRoot", "Skald_Lobby", "OverviewMap"):
            log += f"Processing /Game/Blueprints/Maps/{name}\n"
        verify_preparation(log, path)
        for broken in ("Writable", "Blueprints/Maps/OverviewMap", "Success"):
            with self.assertRaises(RuntimeError):
                verify_preparation(log.replace(broken, "unknown"), path)
