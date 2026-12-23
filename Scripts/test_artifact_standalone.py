"""Exercise a controlled artifact fixture from a rendered network test in standalone."""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-root", type=Path, required=True)
    parser.add_argument("--fixture", required=True, help="NetworkMatch report directory name")
    parser.add_argument("--resolution", choices=("1600x900", "2560x1080"), required=True)
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--warband-end-turn", action="store_true", help="Restore a recovered roster and finish its turn through ordinary campaign commands.")
    parser.add_argument("--returning-fleet", action="store_true", help="Cold restore a controlled pending recovery fleet with reversed endpoints.")
    parser.add_argument("--withdrawal-save", action="store_true", help="Restore the isolated post-withdrawal snapshot.")
    parser.add_argument("--pending-warband", action="store_true", help="Load the isolated pending recovery snapshot from a warband chain.")
    parser.add_argument("--postbattle", action="store_true", help="Save and restore a completed artifact battle snapshot")
    parser.add_argument("--maritime", action="store_true", help="Depart using a controlled postbattle port, save at sea and relaunch")
    parser.add_argument("--atlas", action="store_true", help="Verify printed layout during save restoration")
    parser.add_argument("--atlas-restart", action="store_true", help="Start, quit during automatic placement, and start a fresh match in one process")
    parser.add_argument("--fate-restart", action="store_true", help="Restore a postbattle Fate fixture, quit and start a fresh match in one process")
    args = parser.parse_args()
    if args.pending_warband and not args.postbattle:
        parser.error("--pending-warband requires --postbattle")
    if args.maritime and args.postbattle:
        parser.error("Choose one standalone scenario")
    if not args.fixture.startswith("NetworkMatch-") or not args.fixture.replace("-", "").replace("_", "").isalnum():
        parser.error("Use a disposable rendered NetworkMatch fixture name")
    project = Path(__file__).resolve().parents[1]
    directory = Path(tempfile.mkdtemp(prefix="ArtifactStandalone-", dir=project / "Saved/Diagnostics"))
    print(f"Logs and report: {directory}", flush=True)
    slot = f"Automation_Artifact_{args.fixture}" + ("_Withdrawal" if args.withdrawal_save else "_Pending" if args.pending_warband else "")
    width, height = map(int, args.resolution.split("x"))
    editor = args.engine_root / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    report = {"fixture": args.fixture, "resolution": args.resolution, "stages": []}
    try:
        scenarios = (("BattleSave", "Postbattle custody saved", ()),
                     ("BattleRestore", "Postbattle custody restored", ())) if args.postbattle else (
            ("Create", "Live delivery saved", ("Baggage", "BaggageLoaded")),
            ("Restore", "Restored delivery, armies, phase and travel lock", ()),
            ("Offering", "Offering retired artifact and granted local troops", ("Offering", "OfferingSelected")),
        )
        if args.maritime:
            scenarios = (("FleetSave", "At-sea fleet saved", ()), ("FleetRestore", "At-sea fleet restored", ()),
                         ("FleetAdvance", "Post-attrition fleet saved", ()), ("FleetArrivalRestore", "Post-attrition fleet restored", ()))
        if args.returning_fleet:
            scenarios = (("ReturnFleetSave", "Postbattle custody saved", ()), ("ReturnFleetRestore", "Postbattle custody restored", ()))
        if args.warband_end_turn:
            scenarios = (("WarbandEndTurn", "End turn released warband without crediting army points", ()),)
        if args.atlas_restart or args.fate_restart:
            scenarios = (("AtlasRestart", "Atlas same-process fresh manual deployment verified", ()),)
        for mode, marker, shots in scenarios:
            log = directory / f"{mode}.log"
            process = subprocess.Popen([
                str(editor), str(project / "Skald.uproject"), "/Game/Blueprints/Maps/Skald_Lobby", "-game",
                "-dx12", "-RenderOffscreen", "-ForceRes", "-windowed", f"-ResX={width}", f"-ResY={height}",
                "-nosound", "-unattended", "-nop4", "-nosplash", f"-abslog={log}",
                f"-SkaldArtifactStandalone={mode}", f"-SkaldArtifactFixtureSlot={slot}",
                *(["-SkaldAtlasRun"] if args.atlas or args.atlas_restart or args.fate_restart else []),
                *(["-SkaldFateRestart"] if args.fate_restart else []),
                f"-SkaldCouncilCapture={directory / mode}",
            ], cwd=project, creationflags=subprocess.CREATE_NO_WINDOW)
            stage = {"mode": mode, "pid": process.pid, "exit_code": None, "passed": False}
            report["stages"].append(stage)
            try:
                stage["exit_code"] = process.wait(timeout=args.timeout)
            except subprocess.TimeoutExpired:
                process.terminate()
                stage["exit_code"] = process.wait(timeout=30)
                raise RuntimeError(f"{mode} exceeded its execution budget")
            log_text = log.read_text(encoding="utf-8", errors="replace")
            if stage["exit_code"] != 0 or f"[ArtifactStandalone] {marker}" not in log_text:
                raise RuntimeError(f"{mode} did not complete successfully")
            warband = re.findall(r"\[ArtifactStandalone\] Warband restored Fighters=(\d+) Reports=(\d+) Pending=(\d+)", log_text)
            if warband:
                stage["warbands"] = [dict(zip(("fighters", "reports", "pending"), map(int, row))) for row in warband]
            if args.returning_fleet:
                fleets = re.findall(r"\[ArtifactStandalone\] Returning fleet restored From=(\d+) To=(\d+) Points=(\d+) Die=(\d+) Kit=(\d+)", log_text)
                if not fleets or not any(int(row[2]) and int(row[1]) for row in warband):
                    raise RuntimeError("Returning fleet and pending recovery were not restored")
                stage["fleet"] = dict(zip(("from", "to", "points", "die", "kit"), map(int, fleets[-1])))
                if len(report["stages"])>1 and stage["fleet"] != report["stages"][0]["fleet"]:
                    raise RuntimeError("Fleet manifest changed after relaunch")
            if args.pending_warband and not any(int(row[2]) and int(row[0]) for row in warband):
                raise RuntimeError("Pending recovery was not restored")
            fate = re.findall(r"\[ArtifactStandalone\] (?:Fate restored|Quitting restored Fate) Round=(\d+) Card=(\d+) Draws=(\d+)", log_text)
            if fate:
                round_number, card, draws = map(int, fate[-1])
                stage["fate"] = {"round": round_number, "card": card, "draws": draws}
            if args.fate_restart and (not fate or round_number < 2 or not 1 <= card <= 30 or draws < 1):
                raise RuntimeError("Fresh-match test did not begin with an active Fate")
            for shot in shots:
                with (directory / f"{mode}-{shot}.png").open("rb") as stream:
                    header = stream.read(24)
                if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != (width, height):
                    raise RuntimeError(f"Invalid {mode}-{shot} screenshot")
            stage["passed"] = True
            print(f"Passed {mode} (PID {process.pid}, exit 0)", flush=True)
        return 0
    except (OSError, RuntimeError, subprocess.SubprocessError, struct.error) as error:
        report["failure"] = str(error)
        print(error, flush=True)
        return 1
    finally:
        (directory / "Report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    raise SystemExit(main())
