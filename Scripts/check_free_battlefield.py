"""Run two disposable UE editor games against the isolated movement board."""
import argparse
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def run(editor):
    folder = ROOT / "Saved/Diagnostics/U0325"
    folder.mkdir(parents=True, exist_ok=True)
    dest = Path(tempfile.mkdtemp(prefix="March-", dir=folder))
    print(dest, flush=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]

    def launch(role, url, x, y, seconds):
        log = dest / (role + ".log")
        args = [str(editor), str(ROOT / "Skald.uproject"), url, "-game", "-unattended",
                "-nosound", "-nosplash", "-d3d12", "-RenderOffscreen", "-ForceRes",
                "-SkaldFourArmies", "-SkaldFourArmiesOptimized", "-SkaldArtOfWar",
                "-SkaldChampions", "-SkaldFreeBattlefield", "-SkaldFreeGuest", "-SkaldFreeProbe",
                "-PktLag=35", "-PktLoss=1", "-PktJitter=5", "-ExecCmds=t.MaxFPS 30",
                f"-ResX={x}", f"-ResY={y}", f"-port={port}", f"-seconds={seconds}",
                f"-UserDir={dest / role}", f"-abslog={log}",
                f"-SkaldFreeCapture={dest / (role + '.png')}"]
        with (dest / (role + ".txt")).open("wb") as out:
            return subprocess.Popen(args, stdout=out, stderr=subprocess.STDOUT, cwd=ROOT,
                                    creationflags=subprocess.CREATE_NO_WINDOW)

    def read(role):
        path = dest / (role + ".log")
        return path.read_text(encoding="utf-8-sig", errors="replace") if path.exists() else ""

    host = launch("Host", "/Engine/Maps/Entry?game=/Script/Skald.FreeBattlefieldMode?listen",
                  1600, 900, 62)
    until = time.monotonic() + 120
    while host.poll() is None and time.monotonic() < until:
        if f"IpNetDriver listening on port {port}" in read("Host"):
            break
        time.sleep(.4)
    else:
        raise RuntimeError(f"Listen failed, host exit {host.wait(timeout=90)}")
    guest = launch("Guest", f"127.0.0.1:{port}", 2560, 1080, 32)
    codes = guest.wait(timeout=180), host.wait(timeout=120)
    if any(codes):
        raise RuntimeError(f"Guest, host exits {codes}")
    for role in ("Host", "Guest"):
        if "[FreeMarch] Missing" in read(role) or any(
                not (dest / f"{role}{suffix}.png").is_file() for suffix in ("", "1", "2")):
            raise RuntimeError(f"Missing presentation evidence for {role}")
    check(read("Host"), read("Guest"))
    print("Two clean exits, matching board, destination, receipt count and action budget")


def check(host, guest):
    states = r"\[FreeMarch\] Peer=(-?\d+) Board=(\S+) Revision=(\d+) Centre=([^,]+),([\d.-]+) AP=(\d+) Trail=(\d+)"
    peers = [re.findall(states, log) for log in (host, guest)]
    for rows in peers:
        if [r[2] for r in rows] != ["0", "1", "2"] or rows[1][-2:] != ("1", "2"):
            raise ValueError(f"Unexpected state history {rows}")
        if abs(float(rows[1][3])-1.1188) > 1e-6 or abs(float(rows[1][4])-8.1584) > 1e-6:
            raise ValueError(f"Wrong fractional position {rows}")
        if rows[-1][3:6] != ("1.118800000", "-52.000000000", "0") or int(rows[-1][-1]) < 3:
            raise ValueError(f"Expected routed second move {rows}")
    if len({r[1] for rows in peers for r in rows}) != 1 or peers[0][-1][0] == peers[1][-1][0]:
        raise ValueError("Board changed or peer identity collapsed")
    if [r[1:] for r in peers[0]] != [r[1:] for r in peers[1]]:
        raise ValueError("Diverging peer state")
    orders = re.findall(r"\[FreeMarch\] Request=0 Owner=(\d+) Caller=(\d+) Accepted=(\d) MM=([\d.]+)", host)
    if len(orders) != 3 or sorted((a == b, c) for a, b, c, _ in orders) != [
            (False, "0"), (True, "0"), (True, "1")]:
        raise ValueError(f"Unexpected guest, duplicate or observer decision {orders}")
    if any(a != peers[1][-1][0] or b not in (peers[0][-1][0], peers[1][-1][0])
           for a, b, _, _ in orders):
        raise ValueError("Order routed to an unexpected seat")
    if any(c == "1" and abs(float(mm)-60.198) > 1e-6 for _, _, c, mm in orders):
        raise ValueError("Incorrect expenditure")
    next_order = re.findall(r"\[FreeMarch\] Request=1 Owner=(\d+) Caller=(\d+) Accepted=(\d) MM=([\d.]+)", host)
    previews = re.findall(r"\[FreeMarch\] Preview=([\d.]+) Legal=1 Own=1", guest)
    if len(next_order) != 1 or len(previews) != 2 or abs(float(previews[0])-60.198) > 1e-6:
        raise ValueError("Expected two guest previews and one detour")
    owner, caller, accepted, length = next_order[0]
    if (owner != caller or owner != peers[1][-1][0] or accepted != "1"
            or previews[1] != length or not 60.1584 < float(length) <= 76.2):
        raise ValueError(f"Detour disagreement {next_order} {previews}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", required=True, type=Path)
    run(parser.parse_args().editor.resolve(strict=True))
