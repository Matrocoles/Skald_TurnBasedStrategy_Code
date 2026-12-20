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

    def test_choice_policy(self):
        rows = fixture()
        rows[1] = "SKALD_OPEN choice 0 3 3 5 2"
        self.assertEqual(verify(rows, reverse=False), (28, 7))
        with self.assertRaises(ValueError):
            verify(rows, reverse=True)
        rows = fixture()
        rows[-2] = "SKALD_OPEN choice 1 7 7 1 6"
        self.assertEqual(verify(rows, reverse=True), (28, 7))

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


class Launcher(unittest.TestCase):
    """Exercise the real log reader and report writer without starting Unreal."""

    def simulate(self, reverse=False, mismatch=False):
        import json
        import tempfile
        from pathlib import Path
        from unittest.mock import patch
        from Scripts import test_network_match as runner

        class Process:
            pid = 123
            returncode = None

            def __init__(self, cmd, **kwargs):
                log = Path(next(x.split("=", 1)[1] for x in cmd if x.startswith("-abslog=")))
                port = next(x.split("=", 1)[1] for x in cmd if x.startswith("-port="))
                host = log.stem == "Host"
                ids = [str(i) for i in range(1, 44) if i != 16]
                if mismatch and not host:
                    ids[-1] = "44"
                rows = [f"GameNetDriver listening on port {port}",
                        "ProcessServerTravel: /Game/Blueprints/Maps/L_PersistentRoot",
                        "[NetworkMatch] MatchIdentity PlayerId=" + ("3" if host else "7"),
                        "[NetworkMatch] TerritoryIds " + ",".join(ids),
                        "[NetworkMatch] PlacementEnded PlayerId=3"]
                if host:
                    trace = fixture()
                    if "-SkaldReverseChoices" in cmd:
                        trace[-2] = "SKALD_OPEN choice 1 7 7 1 6"
                    else:
                        trace[1] = "SKALD_OPEN choice 0 3 3 5 2"
                    rows.extend(trace)
                log.write_text("\n".join(rows)+"\n", encoding="utf-8")

            def poll(self):
                return self.returncode

            def terminate(self):
                self.returncode = 0

            def wait(self, timeout):
                return self.returncode

        with tempfile.TemporaryDirectory() as folder:
            args = ["runner", "--tabletop", "--placement-only", "--timeout", "1", "--startup-timeout", "1"]
            if reverse:
                args.append("--reverse-choices")
            with patch("sys.argv", args), patch.object(runner, "__file__", str(Path(folder)/"Scripts"/"runner.py")), \
                 patch.object(runner.subprocess, "CREATE_NO_WINDOW", 0, create=True), \
                 patch.object(runner.subprocess, "Popen", Process):
                result = runner.main()
            report = json.loads(next(Path(folder).rglob("Report.json")).read_text())
            return result, report

    def test_both_orders(self):
        for reverse in (True, False):
            result, report = self.simulate(reverse)
            self.assertEqual(result, 0, report)
            self.assertEqual(report["observation"]["tabletop"]["reverse_choices"], reverse)

    def test_peer_disagreement(self):
        result, report = self.simulate(mismatch=True)
        self.assertEqual(result, 1)
        self.assertIn("TerritoryIds disagreed", report["failure"])
