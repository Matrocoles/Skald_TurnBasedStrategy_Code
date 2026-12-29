import unittest

if __package__:
    from . import test_network_match as driver
else:
    import test_network_match as driver


class Unbroken(unittest.TestCase):
    start = "[NetworkMatch] NaturalStart Revolt=0\n"
    board = "Skald_BM_Forest_Camp_01"
    visible = f"[CampaignReturn] Visible Map=/Game/{board}.{board}\n"
    request = "[NetworkMatch] ForestChainRequested\n"

    def test_arena_neutral_requires_correct_second_map_on_both_peers(self):
        arena = "[CampaignReturn] Visible Map=/Game/Arena/Maps/Demonstration_Battlefields.Demonstration_Battlefields\n"
        request = self.request + "[NetworkMatch] ArenaNeutralRequested\n"
        trace = self.start + arena + self.start + self.visible + self.start
        self.assertEqual(driver.verify_forest_chain(request+trace, trace, arena_neutral=True), self.board)
        for host, client in ((self.request+trace, trace), (request+trace, arena+trace.replace(arena, "")),
                             (request+trace.replace(arena, self.visible), trace)):
            with self.assertRaises(RuntimeError):
                driver.verify_forest_chain(host, client, arena_neutral=True)

    def test_board_on_both_peers(self):
        trace = self.start*2 + self.visible + self.start
        self.assertEqual(driver.verify_forest_chain(self.request+trace, trace), self.board)

    def test_foundation_requires_matching_revised_boards(self):
        original = self.start*2 + self.visible + self.start
        name = self.board + "_Foundation"
        revised = original.replace(self.board, name)
        request = self.request + "[Battlefield] Forest Camp Foundation selected\n"
        self.assertEqual(driver.verify_forest_chain(request+revised, revised), name)
        self.assertEqual(driver.verify_forest_chain(self.request+revised, revised, True), name)
        for host, client in ((original, revised), (revised, original), (original, original)):
            with self.assertRaises(RuntimeError):
                driver.verify_forest_chain(self.request+host, client, True)

    def test_wrong_or_early_map_and_missing_request(self):
        trace = self.start*2 + self.visible + self.start
        for bad in (self.visible+self.start*3, trace.replace("Camp", "Lake"),
                    trace+self.start, self.start*2, self.start*3+self.visible):
            with self.assertRaises(RuntimeError):
                driver.verify_forest_chain(self.request+trace, bad)
        with self.assertRaises(RuntimeError):
            driver.verify_forest_chain(trace, trace)

    def pulse(self, t, count, gap=.25, active=1):
        return (f"[CampaignPulse] UTC=sample{t} Time={t} Gap={gap} Returns=1 Battle=0 "
                f"Pending=1 Driver={active} In={count} Out=20\n")

    def test_gap_and_observed_traffic_are_separate(self):
        raw = self.pulse(1, 1)+self.pulse(3, 1)+self.pulse(24, 2, 21)+"NetworkFailure: ConnectionTimeout"
        result = driver.continuity_evidence(raw)
        self.assertEqual(result["max_tick_gap"], 21)
        self.assertEqual(result["max_unchanged_inbound_seconds"], 2)
        self.assertEqual(result["events"][0]["last_sample"], "sample24")

    def test_driver_restart(self):
        raw = self.pulse(1, 0)+self.pulse(4, 0, active=0)+self.pulse(8, 0)
        self.assertEqual(driver.continuity_evidence(raw)["max_unchanged_inbound_seconds"], 0)

    def test_bounded_and_missing_samples(self):
        result = driver.continuity_evidence("Battle restore stalled")
        self.assertIsNone(result["events"][0]["last_sample"])
        result = driver.continuity_evidence("".join(self.pulse(t, t) for t in range(60)))
        self.assertEqual(len(result["recent"]), 16)
        self.assertEqual(result["samples"], 60)
