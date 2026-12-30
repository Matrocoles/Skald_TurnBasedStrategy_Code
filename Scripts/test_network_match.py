"""Run the Skald host/client match scenario against the Development Editor."""
import argparse
import os
import hashlib
import json
import re
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path


def verify_artifacts(logs, players):
    participants, sites, rolls, expected = set(), set(), set(), []
    for log in logs:
        searches = re.findall(r"\[NetworkMatch\] Search Player=(\d+) Site=(\d+) Mask=(\d+) Miss=(\d+) Rerolls=(\d+)", log)
        if len(searches) != 1:
            raise RuntimeError("Expected one search pair per seat")
        player, site, mask, miss, rerolls = map(int, searches[0])
        participants.add(player)
        sites.add(site)
        rolls.add((mask, miss, rerolls))
        expected.append(f"{player}:{site}:{mask}:2:1:0")
    if participants != players or len(sites) != 2 or min(sites) <= 0 or rolls != {(1, 2, 0), (2, 3, 1)}:
        raise RuntimeError("Unexpected artifact sites, seats or unique draws")
    for log in logs:
        inventory = re.findall(r"\[NetworkMatch\] Artifacts ([^\r\n]+)", log)
        if len(inventory) != 1 or sorted(inventory[0].split(",")) != sorted(expected):
            raise RuntimeError("Artifact inventory mismatch")
    return sorted(expected)


def verify_engineering(logs, players):
    expected, participants = [], set()
    for log in logs:
        orders = re.findall(r"\[NetworkMatch\] Works Player=(\d+) From=(\d+) To=(\d+) Gate=(\d+)", log)
        if len(orders) != 1:
            raise RuntimeError("Missing unique round-two engineering order")
        player, origin, destination, gate = map(int, orders[0])
        if len({origin, destination, gate}) != 3 or min(origin, destination, gate) <= 0:
            raise RuntimeError("Invalid engineering sites")
        participants.add(player)
        expected.extend([f"{player}:{destination}:0:1", f"{player}:{gate}:9:1"])
    if len(players) != 2 or participants != players:
        raise RuntimeError("Engineering participants differ from campaign seats")
    for log in logs:
        stores = re.findall(r"\[NetworkMatch\] Stores ([^\r\n]+)", log)
        if len(stores) != 1 or sorted(stores[0].split(",")) != sorted(expected):
            raise RuntimeError("Replicated engineering inventory differs from the orders")
    return sorted(expected)


def verify_tactical_artifacts(logs, conquest=None):
    if len(logs) != 2:
        raise RuntimeError("Two peer reports required")

    def rows(text, pattern):
        return sorted(tuple(map(int, values)) for values in re.findall(r"\[NetworkMatch\] " + pattern, text))

    if conquest is not None:
        carriers = [rows(log, r"Carrier Site=(\d+) Slot=(\d+) Mask=(\d+)") for log in logs]
        expected = [(conquest["To"], conquest["Owner"], 32)]
        if carriers[0] != carriers[1] or len(carriers[0]) != 1:
            raise RuntimeError("Missing or inconsistent tactical carrier")
        site, slot, mask = carriers[0][0]
        if site != conquest["To"] or slot <= 0 or mask != 32 or any(
                rows(log, r"Captured Site=(\d+) Owner=(\d+) Mask=(\d+)") != expected for log in logs):
            raise RuntimeError("Artifact capture disagrees with natural conquest")
        return dict(carrier=carriers[0][0], capture=expected[0])
    deliveries = [rows(log, r"Delivery Player=(\d+) Site=(\d+) Mask=(\d+)") for log in logs]
    orders = sorted(pair for log in logs for pair in rows(log, r"Works Player=(\d+) From=\d+ To=(\d+) Gate=\d+"))
    if (deliveries[0] != deliveries[1] or len(orders) != 2 or
            [row[:2] for row in deliveries[0]] != orders or {row[2] for row in deliveries[0]} != {1, 2}):
        raise RuntimeError("Relic deliveries do not match fortifications")
    return deliveries[0]


def verify_warband(host, client):
    """Check both ledgers against independent integer recovery and map cost."""
    pattern = (r"\[NetworkMatch\] Warrior Id=(\w+) Site=(\d+) Cost=(\d+) Max=(\d+) "
               r"HP=(\d+) Hurt=(\d+) D10=(\d+) Reroll=(\d+) After=(\d+) Kit=(\d+)")
    rows = sorted(re.findall(pattern, host))
    if not rows or rows != sorted(re.findall(pattern, client)):
        raise RuntimeError("Missing or mismatched warband records")
    final = re.search(r"\[NetworkMatch\] NeutralFinal .*?To=(\d+) Owner=\d+ Army=(\d+)", host)
    if not final:
        raise RuntimeError("Missing occupation totals")
    ids = set()
    points = dice = replacements = held = 0
    for key, *fields in rows:
        site, cost, maximum, hp, hurt, first, second, after, kit = map(int, fields)
        if key in ids or site != int(final[1]) or cost <= 0 or not 0 <= hp <= maximum or maximum == 0:
            raise RuntimeError("Invalid fighter or occupation")
        ids.add(key)
        if bool(first) != (0 < hp < maximum and bool(hurt)) or first > 10 or second > 10 or (second and not first):
            raise RuntimeError("Ineligible recovery die")
        if after != min(maximum, hp + maximum * (second or first) // 10):
            raise RuntimeError("Incorrect recovered HP")
        if kit & held or (not hp and kit):
            raise RuntimeError("Invalid carrier")
        held |= kit
        points += cost if hp else 0
        dice += bool(first)
        replacements += bool(second)
    if points != int(final[2]) or replacements > 1:
        raise RuntimeError("Invalid survivor cost or reroll count")
    return dict(fighters=len(ids), points=points, recovery=dice, rerolls=replacements)



def verify_chain(host, client):
    """Verify the committed roster and physical results of the third battle."""
    def trace(raw):
        def rows(label):
            return re.findall(r"\[NetworkMatch\] " + label + r" ([^\r\n]+)", raw)
        order, final = rows("ChainOrder"), rows("ChainFinal")
        expected, marched = sorted(rows("ChainExpected")), sorted(rows("ChainMarch"))
        survivors = sorted(rows("ChainSurvivor"))
        starts = rows("NaturalStart")
        if len(order) != 1 or len(final) != 1 or len(starts) != 3 or not expected or expected != marched:
            raise RuntimeError("Chained roster selection and spawned payload did not agree")
        def fields(line):
            return dict(re.findall(r"(\w+)=(\S+)", line))
        request, result, battle = map(fields, (order[0], final[0], starts[-1]))
        prior = fields(starts[-2])
        if request["From"] != prior["To"] or request["From"] != battle["From"] or request["To"] != battle["To"] or request["Sent"] != battle["Sent"]:
            raise RuntimeError("Second conquest did not use the captured territory and recorded commitment")
        if sum(int(fields(row)["Cost"]) for row in expected) != int(request["Sent"]):
            raise RuntimeError("Chained roster cost disagrees with committed troops")
        ids = {fields(row)["Id"] for row in survivors}
        sent = {fields(row)["Id"] for row in expected}
        if len(ids) != len(survivors) or request["Held"] in sent or request["Held"] not in ids:
            raise RuntimeError("Held fighter or unique identities were lost")
        at_target = [fields(row) for row in survivors if fields(row)["Site"] == result["To"]]
        captured = result.get("Captured", "1") == "1"
        if any(row["Id"] not in sent for row in at_target) or (captured and (not at_target or sum(int(row["Cost"]) for row in at_target) != int(result["Army"]))) or (not captured and at_target):
            raise RuntimeError("Unexpected survivor identity or casualty accounting")
        rolls = dict(re.findall(r"\[NetworkMatch\] Dice RollId=(\S+) Values=([1-6](?:,[1-6])*)", raw.split("[NetworkMatch] NaturalStart ")[-1]))
        if not rolls or not rows("ChainPublicState"):
            raise RuntimeError("Missing third battle dice or public state")
        return order, expected, survivors, final, rolls, rows("ChainPublicState")
    a,b=trace(host),trace(client)
    if a!=b:
        raise RuntimeError("Chained battle state disagreed between peers")
    return {"order":a[0][0],"fighters":len(a[1]),"survivors":len(a[2]),"final":a[3][0],"rolls":len(a[4])}

def verify_withdrawal(host, client):
    """Require actual authoritative exits and matching returned fighter identities."""
    exits = re.findall(r"\[Withdrawal\] Attack=(\d+) Cost=(\d+) Total=(\d+) Capacity=(\d+) Site=(\d+)", host)
    if len(exits) != 2 or sorted(int(row[0]) for row in exits) != [0, 1]:
        raise RuntimeError("Expected one actual tactical exit per side")
    for side, cost, used, capacity, site in (map(int, row) for row in exits):
        if not 0 < cost == used <= capacity or site <= 0:
            raise RuntimeError("Withdrawal capacity or destination invalid")
    pattern = r"\[NetworkMatch\] WithdrawalWarrior ([^\r\n]+)"
    a, b = sorted(re.findall(pattern, host)), sorted(re.findall(pattern, client))
    if not a or a != b:
        raise RuntimeError("Withdrawal fighter records differ between peers")
    returned = [row for row in a if "Withdrew=1" in row]
    if len(returned) != 1:
        raise RuntimeError("Expected exactly one returning attacker")
    row = dict(re.findall(r"(\w+)=(\S+)", returned[0]))
    attack = next(exit for exit in exits if exit[0] == "1")
    if row["Cost"] != attack[1] or row["Site"] != attack[4] or int(row["HP"]) <= 0:
        raise RuntimeError("Returning fighter did not reconcile with the authoritative exit")
    defender = next(exit for exit in exits if exit[0] == "0")
    selected = [int(site) for raw in (host, client) for site in re.findall(
        r"\[NetworkMatch\] RefugeSelection Player=\d+ Site=(\d+) Choices=\d+", raw) if int(site)]
    if selected != [int(defender[4])]:
        raise RuntimeError("Defender withdrawal disagrees with selected route")
    records = [dict(re.findall(r"(\w+)=(\S+)", event)) for event in a]
    order = re.search(r"\[NetworkMatch\] ChainOrder From=(\d+) To=(\d+) Sent=(\d+) Held=\w+ Army=(\d+)", host)
    final = re.search(r"\[NetworkMatch\] ChainFinal From=\d+ To=\d+ Source=(\d+) Army=(\d+) Turn=\d+(?: Captured=(\d))?", host)
    if not order or not final or len({r["Id"] for r in records}) != len(records):
        raise RuntimeError("Missing reconciliation or duplicate fighter identities")
    sent, before = int(order[3]), int(order[4])
    dead = sum(int(r["Cost"]) for r in records if int(r["HP"]) == 0)
    occupied = sum(int(r["Cost"]) for r in records if int(r["HP"]) > 0 and r["Withdrew"] == "0")
    captured = final[3] != "0"
    if sum(int(r["Cost"]) for r in records) != sent or dead + occupied + int(attack[1]) != sent or (captured and occupied != int(final[2])) or (not captured and occupied) or before - sent + int(attack[1]) != int(final[1]):
        raise RuntimeError("Withdrawn, killed and occupying costs do not reconcile")
    return {"exits": exits, "returned": returned[0], "reports": len(a), "dead": dead, "occupying": occupied, "refuge": selected[0], "captured": captured}

def verify_continuity(host, client):
    """Require two played battles and a settled capture. A fair loss isn't conquest evidence."""
    def require(condition, reason):
        if not condition:
            raise RuntimeError(reason)

    def events(log, label):
        return re.findall(r"\[NetworkMatch\] " + label + r" ([^\r\n]+)", log)

    def one(log, label):
        rows = events(log, label)
        require(len(rows) == 1, f"Expected one {label} on each peer")
        return rows[0]

    def fields(line):
        return {k: int(v) for k, v in re.findall(r"(\w+)=(-?\d+)\b", line)}

    def trace(log):
        require(not re.search(r"\[NetworkMatch\] (ForcedBattleEnd|TacticalStall)", log),
                "Forced or stalled tactical battle")
        faction = fields(one(log, "MatchIdentity"))["Faction"]
        segments = log.split("[NetworkMatch] NaturalStart ")
        require(len(segments) == 3, "Expected exactly two natural battles")
        result = []
        for index, section in enumerate(segments[1:]):
            battle = fields(section.splitlines()[0])
            end = fields(one(section, "RevoltBattleReturned"))
            require(end["Faction"] == faction, "Campaign faction was not restored")
            # The return callback can precede the last opening check or its
            # replicated reinforcement phase. Require legal intermediate
            # phases, then compare the committed grant and public state.
            require(end["Phase"] in ((7, 1) if index == 0 else (2,)),
                    "Battle returned to an illegal strategic phase")
            combat = section.split("[NetworkMatch] RevoltBattleReturned")[0]
            rolls = {}
            for token, faces in re.findall(r"\[NetworkMatch\] Dice RollId=(\S+) Values=([1-6](?:,[1-6])*)", combat):
                require(rolls.setdefault(token, faces) == faces, "Conflicting die faces")
            require(rolls and events(combat, "BattleRound") and events(combat, "BattleReturned"),
                    "Missing tactical evidence")
            result.append((battle, rolls))
        return (result, one(log, "RevoltFinal"), one(log, "RevoltPublicState"),
                one(log, "NeutralPublicState"), one(log, "NeutralFinal"))

    host_trace = trace(host)
    battles, _, _, _, final = host_trace
    require(host_trace == trace(client), "Natural battle traces or final state differ")
    seed = fields(one(host, "RevoltSeed"))
    for idx in (1, 2):
        require(any(events(raw.split("[NetworkMatch] NaturalStart ")[idx].split(
            "[NetworkMatch] RevoltBattleReturned")[0], "TacticalAttackStarted") for raw in (host, client)),
            f"No confirmed tactical attack in battle {idx}")
    first, second = [row[0] for row in battles]
    require(first["Revolt"] == 1 and first["Neutral"] == 0 and
            first["From"] == first["To"] == seed["Capital"] and first["Sent"] == 5 and first["Defence"] == 10,
            "Missing capital revolt")
    require(second["Revolt"] == 0 and second["Neutral"] == 1 and second["To"] == seed["Regular"]
            and second["From"] != second["To"] and second["Sent"] > 0 and second["Defence"] == 3,
            "Missing populated neutral assault")
    require(not battles[0][1].keys() & battles[1][1].keys(), "Reused dice across battles")
    records = [fields(line) for line in re.findall(r"\[CampaignResolution\] ([^\r\n]+)", host)]
    require(len(records) == 2, "Expected two authoritative resolutions")
    for start, record in zip((first, second), records):
        a, d = record["AttackLeft"], record["DefenceLeft"]
        require(record["Site"] == start["To"] and record["Sent"] == start["Sent"] and
                0 <= a <= start["Sent"] and 0 <= d <= start["Defence"] and
                not (a and d) and record["Army"] == a + d, "Invalid survivor accounting")
    revolt, assault = records
    pools = re.findall(r"\[RevoltPools\] ([^\r\n]+)", host)
    guard = revolt["DefenceLeft"]
    require(len(pools) == 1 and fields(pools[0]) == dict(GuardLost=10-guard, RegularLost=0,
            GuardLeft=guard, RegularLeft=0), "Capital garrison casualties disagree with survivors")
    require(revolt["Owner"] == (seed["Owner"] if revolt["DefenceLeft"] else 0), "Wrong capital owner")
    require(assault["AttackLeft"] > 0, "Neutral assault did not capture the site. Retain this run and retry for conquest coverage.")
    expected = dict(Active=seed["Owner"], Turn=2, From=second["From"], Source=assault["Before"] - second["Sent"],
                    To=seed["Regular"], Owner=seed["Owner"], Army=assault["AttackLeft"], Neutral=0, Due=3)
    require(assault["Owner"] == seed["Owner"] and expected["Source"] >= 1 and fields(final) == expected,
            "Capture, occupation, next revolt or turn restoration is incorrect")
    return dict(rolls=[len(row[1]) for row in battles], capital=revolt, conquest=expected)


class BudgetExceeded(RuntimeError):
    pass


class ProgressStalled(RuntimeError):
    pass


def wait_for(processes, deadline, message, condition):
    while time.monotonic() < deadline:
        if condition():
            return
        if any(process.poll() is not None for process in processes):
            raise RuntimeError(f"{message} An Unreal process exited.")
        time.sleep(0.5)
    raise BudgetExceeded(message)


def find_marker(log, pattern):
    if not log.exists():
        return None
    return re.search(pattern, log.read_text(encoding="utf-8", errors="replace"))


class MatchMarkers:
    """Collect checkpoints without repeatedly reading verbose Unreal logs."""

    def __init__(self, path):
        self.path = path
        self.offset = 0
        self.pending = b""
        self.lines = []

    def update(self):
        if not self.path.exists():
            return
        with self.path.open("rb") as stream:
            stream.seek(self.offset)
            data = stream.read()
            self.offset = stream.tell()
        lines = (self.pending + data).split(b"\n")
        self.pending = lines.pop()
        self.lines.extend(
            line.decode("utf-8", errors="replace")
            for line in lines
            if b"[NetworkMatch]" in line or b"[MatchElimination]" in line or b"[MatchAbandonment]" in line
            or b"ProcessServerTravel:" in line
            or b"TriggerManualAttackRoll: Awaiting dice arena completion" in line
            or b"[Battle] Attack resolved:" in line or b"submitted: dice=" in line
            or b"Reinforcements can only be placed" in line or b"Move request failed:" in line
            or b"[DiceFairness]" in line
        )

    def values(self, name):
        marker = f"[NetworkMatch] {name}"
        return [line.partition(marker)[2].strip() for line in self.lines
                if marker in line and line.partition(marker)[2][:1] in ("", " ", "\r")]


def observe_complete_match(host, client, checkpoints, retreat_only=False):
    peers = (host, client)
    for peer in peers:
        peer.update()
    stalls = host.values("TacticalStall")
    if stalls:
        raise ProgressStalled(f"Tactical progression watchdog: {stalls[-1]}")

    observed = {
        name: all(peer.values(name) for peer in peers)
        for name in ("MatchIdentity", "TerritoryIds", "PlacementEnded", "BattlePreparation",
                     "FighterSelectionSubmitted", "BattleLoaded", "BattleRound", "EndScreen", "MenuReturned")
    }
    if retreat_only:
        # The defender can retreat before the other seat receives the transient prompt.
        observed["BattlePreparation"] = bool(host.values("BattlePreparation"))
    observed["LobbyReady"] = any(
        "ProcessServerTravel: /Game/Blueprints/Maps/L_PersistentRoot" in line
        for line in host.lines
    )
    observed["TacticalAttackStarted"] = any(peer.values("TacticalAttackStarted") for peer in peers)
    observed["StrategicTurns"] = all(len(peer.values("StrategicTurn")) >= 2 for peer in peers)
    reconciled_count = len(certified_battles(host, client))
    observed["BattleReconciled"] = reconciled_count >= 1
    observed["BattlesReconciled"] = reconciled_count >= 5
    tactical_ids = {match[1] for line in host.lines
                    if (match := re.search(r"TriggerManualAttackRoll: Awaiting dice arena completion \(RollId=(\S+),", line))}
    common_rolls = set(host.values("Dice")) & set(client.values("Dice"))
    observed["DiceAgreement"] = any(
        match[1] in tactical_ids for roll in common_rolls
        if (match := re.fullmatch(r"RollId=(\S+) Values=[1-6](?:,[1-6])*", roll))
    )
    observed["ConsecutiveAttackAccepted"] = any(peer.values("ConsecutiveAttackAccepted") for peer in peers)
    observed["DefenderRetreated"] = any(peer.values("DefenderRetreated") for peer in peers)
    observed["EliminationObserved"] = any("[MatchElimination]" in line for line in host.lines)
    terminal = [peer.values("TerminalResult") for peer in peers]
    terminal_travels = sum("ProcessServerTravel:" in line and "/EndScreen" in line for line in host.lines)
    if (terminal_travels == 1 and not any("[MatchAbandonment]" in line for line in host.lines)
            and all(len(values) == 1 for values in terminal)):
        final = [re.fullmatch(r"Winner=([1-9]\d*) Outcome=(Victory|Defeat)", values[-1]) for values in terminal]
        if all(final) and final[0][1] == final[1][1]:
            observed["TerminalResult"] = {value[2] for value in final} == {"Victory", "Defeat"}
    for name, reached in observed.items():
        if reached and name in checkpoints and not checkpoints[name]:
            checkpoints[name] = True
            print(f"Passed {name}", flush=True)
    return all(checkpoints.values())


def certified_battles(host, client):
    """Correlate the host's combat evidence with both peers' tokenized return."""
    matching_rolls = set(host.values("Dice")) & set(client.values("Dice"))
    matching_ids = {value.split()[0].removeprefix("RollId=") for value in matching_rolls}
    matching_returns = set(host.values("BattleCommitted")) & set(client.values("BattleCommitted"))
    completed = {}
    active_id = None
    for line in host.lines:
        if match := re.search(r"\[NetworkMatch\] BattleOpened Id=(\S+)", line):
            active_id = match[1].casefold()
            rolls = set()
            lethal_attack = False
        elif active_id:
            if match := re.search(r"Awaiting dice arena completion \(RollId=(\S+),", line):
                rolls.add(match[1])
            if "[Battle] Attack resolved:" in line and re.search(r"RemainingHP=0\b", line):
                lethal_attack = True
            if "[NetworkMatch] BattleCommitted " in line:
                returned = line.partition("[NetworkMatch] BattleCommitted ")[2].strip()
                if returned.split()[0].removeprefix("Id=").casefold() == active_id:
                    if returned in matching_returns and lethal_attack and rolls & matching_ids:
                        completed[active_id] = returned
                active_id = None
    return completed


class MatchProgress:
    """Bound waits between meaningful milestones independently of total runtime."""

    def __init__(self, seconds):
        self.limit = seconds
        self.last = time.monotonic()
        self.cursor = 0
        self.stage = "lobby"
        self.events = 0
        self.stage_seconds = {}

    def update(self, host):
        transitions = {"LobbyReady": "initial placement", "PlacementEnded": "strategic",
                       "StrategicTurn": "strategic", "BattlePreparation": "battle preparation",
                       "BattleOpened": "fighter deployment and initiative", "BattleRound": "tactical",
                       "BattleCommitted": "overworld reconciliation", "DefenderRetreated": "strategic",
                       "TerminalResult": "terminal travel", "EndScreen": "menu return"}
        for line in host.lines[self.cursor:]:
            name = line.partition("[NetworkMatch] ")[2].split(" ", 1)[0].strip()
            attack_resolved = "[Battle] Attack resolved:" in line
            if name in transitions or attack_resolved:
                now = time.monotonic()
                self.stage_seconds[self.stage] = self.stage_seconds.get(self.stage, 0) + now - self.last
                self.stage = transitions.get(name, self.stage)
                self.last = now
                self.events += 1
        self.cursor = len(host.lines)
        idle = time.monotonic() - self.last
        if idle >= self.limit:
            raise ProgressStalled(f"No meaningful host progression for {idle:.1f}s during {self.stage}.")


def check_packaged_exit(executable, directory, budget, cycles):
    executable = executable.resolve(strict=True)
    results = []
    for index in range(1, cycles + 1):
        log = directory / f"Packaged-{index}.log"
        command = [str(executable), "/Game/Blueprints/Maps/Skald_Lobby", "-d3d12",
                   "-RenderOffscreen", "-nosound", "-unattended", "-nosplash",
                   "-ExecCmds=Quit", f"-abslog={log}"]
        started = time.monotonic()
        process = subprocess.Popen(command, cwd=executable.parent, creationflags=subprocess.CREATE_NO_WINDOW)
        timed_out = False
        try:
            process.wait(timeout=budget)
        except subprocess.TimeoutExpired:
            timed_out = True
            process.kill()
            process.wait(timeout=10)
        lobby = bool(find_marker(log, r"Bringing World .*Skald_Lobby.* up for play"))
        result = {"cycle": index, "pid": process.pid, "exit_code": process.returncode,
                  "seconds": time.monotonic() - started, "timed_out": timed_out,
                  "lobby_started": lobby, "arguments": command,
                  "passed": lobby and not timed_out and process.returncode == 0}
        results.append(result)
        print(f"Packaged cycle {index}: PID {process.pid}, exit {process.returncode}, lobby={lobby}", flush=True)
    return results



def compare_champion_awards(host, guest):
    def latest(log, source):
        events = re.findall(
            rf"\[Champions\] {source} Profile=(\S+) Faction=(\d+) Slot=(\d+) Side=(\d+) Mask=(\d+)", log
        )
        return {(profile, faction, slot, side): int(mask) for profile, faction, slot, side, mask in events}

    authority = latest(host, "Authority")
    replicated = latest(guest, "Replicated")
    if not authority or authority != replicated:
        raise RuntimeError(f"Champions award mismatch: host={authority}, guest={replicated}")
    return [
        dict(profile=profile, faction=int(faction), slot=int(slot), side=int(side), mask=mask)
        for (profile, faction, slot, side), mask in sorted(authority.items())
    ]


TRIAL_SEATS = {"kingsworn": 1, "ironfist": 2, "runebound": 3, "omenwood": 4}
TRIAL_PAIRS = {a + "-" + b: (x, y) for a, x in TRIAL_SEATS.items()
               for b, y in TRIAL_SEATS.items() if x != y}


def trial_switches(pair):
    host, guest = TRIAL_PAIRS[pair]
    return [f"-SkaldTrialHost={host}", f"-SkaldTrialGuest={guest}"]


def trial_profiles(pair, profiles):
    prefixes = {1: "KIN", 2: "IRN", 3: "RUN", 4: "OME"}
    if pair not in TRIAL_PAIRS or len(profiles) != 2:
        raise ValueError("Specify a trial pair and two fighter IDs")
    for profile, seat in zip(profiles, TRIAL_PAIRS[pair]):
        if not re.fullmatch(prefixes[seat] + r"-(0[1-9]|1[01])", profile):
            raise ValueError(f"Invalid fighter {profile} for seat {seat}")
    return [f"-SkaldTrialA={profiles[0]}", f"-SkaldTrialB={profiles[1]}"]


def verify_trial_pawns(log, friendly, enemy):
    seen = set(re.findall(r"\[NetworkMatch\] TrialPawn Friendly=([01]) Profile=(\S+)", log))
    if seen != {("1", friendly), ("0", enemy)}:
        raise RuntimeError(f"Trial fighter mismatch for {friendly} vs {enemy}, observed {sorted(seen)}")


def verify_forest_chain(host, client, foundation=False, arena_neutral=False):
    foundation = foundation or "[Battlefield] Forest Camp Foundation selected" in host
    board = "Skald_BM_Forest_Camp_01" + ("_Foundation" if foundation else "")
    if "[NetworkMatch] ForestChainRequested" not in host:
        raise RuntimeError("Missing host Forest Camp request")
    if arena_neutral and "[NetworkMatch] ArenaNeutralRequested" not in host:
        raise RuntimeError("Missing host Arena request")
    for peer, raw in (("Host", host), ("Client", client)):
        starts = raw.split("[NetworkMatch] NaturalStart ")
        if len(starts) != 4:
            raise RuntimeError(f"{peer} did not start exactly three natural battles")
        # The visible event occurs before NaturalStart on the same peer.
        if arena_neutral:
            second = re.findall(r"\[CampaignReturn\] Visible Map=(\S+)", starts[1])
            if not second or second[-1] != "/Game/Arena/Maps/Demonstration_Battlefields.Demonstration_Battlefields":
                raise RuntimeError(f"{peer} did not stream Arena for battle two")
        visible = re.findall(r"\[CampaignReturn\] Visible Map=(\S+)", starts[2])
        if not visible or visible[-1].split("/")[-1] != f"{board}.{board}":
            raise RuntimeError(f"{peer} did not stream Forest Camp for battle three")
    return board


def continuity_evidence(raw):
    """Summarize observations without attributing the cause of a timeout."""
    pulse = re.compile(r"\[CampaignPulse\] UTC=(\S+) Time=([\d.]+) Gap=([\d.]+) Returns=(\d+) "
                       r"Battle=(\d) Pending=(\d) Driver=(\d) In=(\d+) Out=(\d+)")
    recent, events = [], []
    peak_gap = quiet = 0.0
    last_bytes = last_change = None
    samples = 0
    for line in raw.splitlines():
        matched = pulse.search(line)
        if matched:
            utc, stamp, gap, returns, battle, pending, driver, received, sent = matched.groups()
            now = float(stamp)
            samples += 1
            peak_gap = max(peak_gap, float(gap))
            if driver != "1" or received != last_bytes or last_change is None:
                last_change = now
            last_bytes = received if driver == "1" else None
            quiet = max(quiet, now-last_change)
            recent.append(dict(utc=utc, gap=float(gap), returns=int(returns), battle=int(battle),
                               pending=int(pending), driver=int(driver), received=int(received), sent=int(sent)))
            recent = recent[-16:]
        else:
            for marker in ("Connection TIMED OUT", "ConnectionTimeout", "UNetConnection::Tick: Connection",
                           "Battle restore stalled", "[CampaignReturn] Release", "[CampaignReturn] Visible",
                           "BattleLevelManager: Battle level unloaded", "[NetworkMatch] RevoltBattleReturned",
                           "[NetworkMatch] TacticalStall", "[NetworkMatch] Abandonment"):
                if marker in line:
                    events.append(dict(event=marker, last_sample=recent[-1]["utc"] if recent else None))
                    events = events[-24:]
                    break
    return dict(samples=samples, max_tick_gap=peak_gap, max_unchanged_inbound_seconds=round(quiet, 3),
                recent=recent, events=events)


def route_evidence(log):
    """Retain the last decisions even when a watchdog stops the battle."""
    decisions = []
    for row in log.splitlines():
        if "[TrialRoute] " not in row:
            continue
        raw = row.split("[TrialRoute] ", 1)[1]
        values = {k: int(v) for k, v in re.findall(r"\b(\w+)=(-?\d+)(?=\s|$)", raw)}
        if not {"Driver", "Goals", "Before", "After", "Accessible", "Checked"} <= values.keys():
            continue
        if values["After"] >= 0:
            reason = "destination selected"
        elif not values["Goals"]:
            reason = "no attack anchor"
        elif values["Before"] < 0:
            reason = "no connected route within step limit"
        elif not values["Before"]:
            reason = "attack anchor here"
        elif not values["Accessible"]:
            reason = "no stopping point in budget"
        elif not values["Checked"]:
            reason = "no improving destination"
        else:
            reason = "all improving destinations rejected"
        decisions.append(dict(actor="driver" if values["Driver"] else "AI", reason=reason, raw=raw))
    return dict(count=len(decisions), recent=decisions[-32:])


def validate_army_identity(log, expected):
    found = re.findall(r"\[NetworkMatch\] MatchIdentity PlayerId=\d+ Faction=(\d+)\b", log)
    if not found or any(int(value) != expected for value in found):
        raise RuntimeError(f"Expected seat faction {expected}, saw {found}")
    if "Four Armies missing " in log:
        raise RuntimeError("Missing native model during roster test")


def verify_preparation(log, cache):
    """Reject silent graph fallback or a successful commandlet with no campaign maps."""
    normalized = log.replace("\\", "/").lower()
    expected = cache.resolve().as_posix().lower()
    if f"using data cache path {expected}: writable" not in normalized:
        raise RuntimeError("The requested private DDC was not used")
    for name in ("Skald_Lobby", "L_PersistentRoot", "OverviewMap"):
        if not re.search(r"(?:processing |loading .*?/content/)(?:/game/)?blueprints/maps/" +
                         name.lower() + r"(?:\.umap)?(?:\s|$)", normalized):
            raise RuntimeError(f"Missing prepared map {name}")
    if "success - 0 error(s)" not in normalized:
        raise RuntimeError("Editor did not confirm a successful DDC fill")


def prepare_travel(editor, project, output, cache):
    cache = cache.resolve()
    cache.mkdir(parents=True, exist_ok=True)
    log = output / "Prepare.log"
    start = time.monotonic()
    print(f"Preparing lobby, campaign root and overworld before connecting. Progress: {log}", flush=True)
    maps = "+".join((project.parent / "Content/Blueprints/Maps" / name).as_posix()
                    for name in ("Skald_Lobby", "L_PersistentRoot", "OverviewMap"))
    with (output / "PrepareConsole.txt").open("wb") as console:
        subprocess.run([str(editor), str(project), "-run=DerivedDataCache", "-fill", f"-Map={maps}",
                        "-TargetPlatform=WindowsEditor", "-ddc=NoZenLocalFallback",
                        f"-LocalDataCachePath={cache}", f"-UserDir={output / 'Preflight'}",
                        f"-abslog={log}", "-nop4", "-unattended", "-NullRHI", "-nosound", "-nosplash"],
                       cwd=project.parent, stdout=console, stderr=subprocess.STDOUT, check=True,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    verify_preparation(log.read_text(errors="replace"), cache)
    elapsed = round(time.monotonic() - start, 3)
    print(f"Preparation finished in {elapsed}s. Starting multiplayer.", flush=True)
    return elapsed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine-root", type=Path, default=Path("D:/UE5.5.4"))
    parser.add_argument("--timeout", type=int, help="Overall seconds after host startup (complete and natural revolt modes default to 2400, other modes to 150).")
    parser.add_argument("--startup-timeout", type=int, default=90)
    parser.add_argument("--package-exe", type=Path,
                        help="Check a staged Skald game executable with DirectX 12 offscreen.")
    parser.add_argument("--package-cycles", type=int, default=5)
    parser.add_argument("--idle-timeout", type=int, default=120,
                        help="Maximum seconds between meaningful host milestones in complete mode.")
    parser.add_argument("--five-battles", action="store_true",
                        help="Stop at five certified tactical battles instead of requiring terminal victory.")
    parser.add_argument("--build", action="store_true")
    parser.add_argument("--menu-flow", action="store_true",
                        help="Host and join using the actual main menu and lobby widgets.")
    parser.add_argument("--menu-departure", action="store_true",
                        help="Leave the guest lobby through its button, then rejoin the same host.")
    parser.add_argument("--dice-resolution", choices=("1600x900", "2560x1080"), default="1600x900",
                        help="Rendered size for a dice-only capture scenario.")
    parser.add_argument("--rules-only", action="store_true",
                        help="Run the isolated Skald automation fixtures without launching a network match.")
    parser.add_argument("--retreat-only", action="store_true",
                        help="Verify defender retreat through the ordinary network command path.")
    parser.add_argument("--disconnect", choices=("preparation", "results", "clash"))
    parser.add_argument("--placement-only", action="store_true",
                        help="Stop after both players confirm deployment.")
    parser.add_argument("--capture-overview", action="store_true",
                        help="Capture both overview HUDs in a DX12 offscreen placement test.")
    parser.add_argument("--capture-dice", action="store_true",
                        help="Capture physical initiative and attack insets on both peers in DX12 offscreen synchronization mode.")
    parser.add_argument("--camera-check", action="store_true",
                        help="Use a controlled Argoth attack and capture both opening views.")
    parser.add_argument("--legend-hall-check", action="store_true",
                        help="Open and capture the campaign Hall of Legends on both peers after camera restoration.")
    parser.add_argument("--require-optimized", action="store_true",
                        help="Reject original meshes, missing portraits and invalid LOD budgets in flagged fixtures")
    parser.add_argument("--trial-fighters", nargs=2, metavar=("HOST", "GUEST"),
                        help="Argoth only. Choose profiles in seat order, e.g. RUN-01 OME-04.")
    parser.add_argument("--trial-pair", choices=sorted(TRIAL_PAIRS),
                        help="Select distinct Champions factions in host-guest order.")
    parser.add_argument("--runebound-omenwood", action="store_true",
                        help="Use Runebound host and Omenwood guest with --four-armies")
    parser.add_argument("--champions", action="store_true", help="Enable the battle feat pilot on both peers")
    parser.add_argument("--clash-response", choices=("decline", "timeout", "capture"),
                        help="Exercise optional decisions through a pass RPC, the real timeout, or rendered HUD acceptance.")
    parser.add_argument("--clash-route-trace", action="store_true", help="Include production AI approach diagnostics.")
    parser.add_argument("--clash-guest", action="store_true", help="Seat Kingsworn on the guest for Clash prompts.")
    parser.add_argument("--art-of-war", action="store_true", help="Opt into measured Four Armies combat on both peers")
    parser.add_argument("--four-armies", action="store_true",
                        help="Use the canonical roster and native miniature bindings on both peers.")
    parser.add_argument("--miniature-preview", action="store_true",
                        help="Display locally imported tabletop archer meshes on the camera fixture pawns.")
    parser.add_argument("--complete", action="store_true",
                        help="Drive legal commands until both peers observe the end screen and lobby return.")
    parser.add_argument("--observe-sync", action="store_true",
                        help="Compare settled public territory and player state after a single battle.")
    parser.add_argument("--multi-refuge", action="store_true",
                        help="Prefer two legal exits and verify the defender selection after attacker readiness.")
    parser.add_argument("--prepare-ddc", type=Path,
                        help="Build the three editor travel maps in a private cache before opening a connection.")
    parser.add_argument("--runtime-profile", action="store_true",
                        help="Collect frame/streaming samples and short GPU captures per rendered peer.")
    parser.add_argument("--dice-fairness", action="store_true",
                        help="Log authoritative physical, recovery and numeric roll records on the host.")
    parser.add_argument("--pkt-lag", type=int, default=0, help="Simulated latency in milliseconds.")
    parser.add_argument("--pkt-loss", type=int, default=0, help="Simulated packet loss percentage.")
    parser.add_argument("--pkt-jitter", type=int, default=0, help="Simulated packet jitter in milliseconds.")
    parser.add_argument("--tabletop", action="store_true",
                        help="Require the full 42-site opening and verify the authoritative trace.")
    parser.add_argument("--reverse-choices", action="store_true",
                        help="Choose opponent for deployment and self for campaign in a tabletop test.")
    parser.add_argument("--auto-deploy", action="store_true",
                        help="Place one opening batch manually, then automate remaining batches and reinforcements.")
    parser.add_argument("--campaign-turns", action="store_true", help="Validate two tabletop campaign rounds and fortification through real RPCs.")
    parser.add_argument("--revolts", action="store_true", help="Controlled tabletop revolt and neutral scenario with ordinary server commands.")
    parser.add_argument("--withdrawal", action="store_true", help="Exercise tactical exits in the chained conquest.")
    parser.add_argument("--warband-chain", action="store_true", help="Continue a natural neutral conquest into a second legal attack with its surviving warband.")
    parser.add_argument("--natural-revolts", action="store_true",
                        help="Play a capital rising and populated neutral conquest to completion with --tabletop.")
    parser.add_argument("--artifacts", action="store_true",
                        help="Exercise search, stale orders, duplicate draws and replicated holdings in round two.")
    parser.add_argument("--engineering", action="store_true",
                        help="Extend --tabletop campaign rounds with construction and equipment transport.")
    parser.add_argument("--capture-council", choices=("1600x900", "2560x1080"),
                        help="Render and exercise the War Council and baggage widgets for both engineering seats.")
    parser.add_argument("--atlas", action="store_true", help="Verify printed anchors, canonical graph and optional rendered North Up and troop counters.")
    parser.add_argument("--maritime", action="store_true", help="Use a controlled ordinary sea route for the natural neutral conquest.")
    parser.add_argument("--tactical-artifacts", action="store_true",
                        help="Add controlled relics to Engineering or natural neutral conquest.")
    parser.add_argument("--shared-gpu", action="store_true",
                        help="Use medium shadows, GI, reflections and textures for two tactical renders on one GPU.")
    parser.add_argument("--capture-tactical", choices=("1600x900", "2560x1080"),
                        help="Render artifact carrier planning and inspect the battle HUD in a natural revolt scenario.")
    parser.add_argument("--sound", action="store_true", help="Enable audio during editor gameplay validation")
    parser.add_argument("--support-hud", choices=("mend", "inspire"),
                        help="Field support units and exercise the rendered order picker on both peers.")
    parser.add_argument("--omenwood-support", action="store_true",
                        help="Seed an editor-only support unlock and require Lifewind or Song on one recipient per peer.")
    parser.add_argument("--arena-neutral", action="store_true",
                        help="Require the historical Arena board for battle two of the Forest chain")
    parser.add_argument("--forest-chain", action="store_true",
                        help="Require the third natural withdrawal battle on the Forest Camp board")
    parser.add_argument("--foundation", action="store_true",
                        help="Require the revised Forest Camp and survey each natural battle")
    args = parser.parse_args()
    if args.multi_refuge and not args.withdrawal:
        parser.error("--multi-refuge requires --withdrawal")
    if args.prepare_ddc and (args.package_exe or args.rules_only):
        parser.error("--prepare-ddc is for editor peers only")
    if args.shared_gpu and not args.capture_tactical:
        parser.error("--shared-gpu requires --capture-tactical")
    if args.arena_neutral and not args.forest_chain:
        parser.error("--arena-neutral requires --forest-chain")
    if args.foundation and not args.forest_chain:
        parser.error("--foundation requires --forest-chain")
    if args.forest_chain and not (args.withdrawal and args.champions):
        parser.error("--forest-chain requires --withdrawal and --champions")
    if args.trial_fighters:
        if not args.camera_check or args.legend_hall_check:
            parser.error("--trial-fighters needs the isolated Argoth camera scenario")
        try:
            trial_profiles(args.trial_pair, args.trial_fighters)
        except ValueError as err:
            parser.error(str(err))
    if args.trial_pair and (not args.champions or args.runebound_omenwood or args.clash_guest
                            or args.clash_response or args.rules_only or args.support_hud
                            or args.placement_only or args.retreat_only or args.disconnect):
        parser.error("--trial-pair needs Champions combat without preset factions or reaction fixtures")
    if args.omenwood_support and not args.support_hud:
        parser.error("--omenwood-support requires --support-hud mend or inspire")
    if args.support_hud and not (args.tabletop and args.champions and args.capture_dice
                                and args.runebound_omenwood and not args.camera_check):
        parser.error("--support-hud requires --tabletop --champions --capture-dice --runebound-omenwood")
    if args.champions and not args.art_of_war:
        parser.error("--champions requires --art-of-war")
    if args.clash_response and (not args.champions or not args.camera_check):
        parser.error("--clash-response requires a Champions camera scenario")
    if args.clash_guest and (not args.champions or (not args.clash_response and args.disconnect != "clash") or args.runebound_omenwood):
        parser.error("--clash-guest requires a Kingsworn/Ironfist Clash response scenario")
    if args.disconnect == "clash" and not (args.champions and args.clash_guest):
        parser.error("--disconnect clash requires --champions --clash-guest")
    if args.art_of_war and (not args.four_armies or args.package_exe):
        parser.error("--art-of-war requires --four-armies in an editor scenario")
    if args.require_optimized and not (args.rules_only and args.four_armies):
        parser.error("--require-optimized needs --rules-only --four-armies")
    if args.runebound_omenwood and (args.rules_only or args.package_exe):
        parser.error("--runebound-omenwood needs a live network scenario")
    if args.runebound_omenwood and not args.four_armies:
        parser.error("--runebound-omenwood requires --four-armies")
    if args.menu_departure and not args.menu_flow:
        parser.error("--menu-departure requires --menu-flow")
    if args.withdrawal and not args.warband_chain:
        parser.error("--withdrawal requires --warband-chain")
    if args.warband_chain and not (args.tabletop and args.natural_revolts and args.tactical_artifacts) or args.warband_chain and args.maritime:
        parser.error("--warband-chain requires --tabletop --natural-revolts --tactical-artifacts on land")
    if args.atlas and not args.tabletop:
        parser.error("--atlas requires --tabletop")
    if args.maritime and not args.natural_revolts:
        parser.error("--maritime requires --natural-revolts")
    if args.capture_tactical and not (args.tactical_artifacts and args.natural_revolts):
        parser.error("--capture-tactical requires --tactical-artifacts --natural-revolts")
    if args.tactical_artifacts and (not (args.engineering or args.natural_revolts) or args.capture_council):
        parser.error("--tactical-artifacts requires --engineering or --natural-revolts without council capture")
    if args.capture_council and not (args.engineering or args.artifacts):
        parser.error("--capture-council requires --engineering or --artifacts")
    if args.artifacts and args.engineering:
        parser.error("Run --artifacts and --engineering separately")
    args.campaign_turns |= args.engineering or args.artifacts
    args.revolts |= args.natural_revolts
    if args.revolts:
        if not args.tabletop or args.campaign_turns or args.complete or args.five_battles or args.retreat_only or args.observe_sync or args.disconnect or args.rules_only or args.package_exe or args.capture_overview:
            parser.error("--revolts requires an independent --tabletop network scenario")
        args.placement_only = True
    if args.campaign_turns:
        if not args.tabletop or args.complete or args.five_battles or args.retreat_only or args.observe_sync or args.disconnect or args.rules_only or args.package_exe:
            parser.error("--campaign-turns requires an independent --tabletop network scenario")
        args.placement_only = True
    # Setup allocation can vary the casualty snapshot arriving on the first overview frame.
    # Require the existing settled-state comparison for the Auto Deploy battle smoke.
    if args.auto_deploy and not (args.placement_only or args.complete or args.five_battles or args.disconnect or args.retreat_only):
        args.observe_sync = True
    if args.auto_deploy and not args.tabletop:
        parser.error("--auto-deploy requires --tabletop")
    if args.reverse_choices and not args.tabletop:
        parser.error("--reverse-choices requires --tabletop")
    if args.tabletop and (args.rules_only or args.package_exe):
        parser.error("--tabletop requires a network editor scenario")
    if args.capture_overview and (not args.placement_only or args.rules_only or args.package_exe):
        parser.error("--capture-overview requires --placement-only.")
    if args.miniature_preview and not args.camera_check:
        parser.error("--miniature-preview requires --camera-check.")
    if args.legend_hall_check and not args.camera_check:
        parser.error("--legend-hall-check requires --camera-check.")
    if args.camera_check and not (args.tabletop and args.observe_sync and args.capture_dice):
        parser.error("--camera-check requires --tabletop --observe-sync --capture-dice.")
    if args.camera_check and (args.complete or args.five_battles or args.retreat_only or
                              args.revolts or args.placement_only or args.disconnect):
        parser.error("--camera-check requires the single-battle synchronization scenario.")
    if args.capture_dice and (not (args.observe_sync or args.natural_revolts or args.support_hud) or args.capture_overview or args.rules_only or args.package_exe):
        parser.error("--capture-dice requires --observe-sync or --natural-revolts.")
    args.complete |= args.five_battles
    args.timeout = args.timeout if args.timeout is not None else (2400 if args.complete or args.natural_revolts else 150)
    if min(args.timeout, args.startup_timeout, args.idle_timeout, args.package_cycles) <= 0:
        parser.error("execution budgets must be positive")
    if args.package_exe and (args.complete or args.rules_only or args.retreat_only or args.disconnect or
                             args.observe_sync or args.placement_only or args.build):
        parser.error("--package-exe runs packaged exit checks independently")
    if args.retreat_only and (args.complete or args.observe_sync or args.placement_only or args.disconnect or args.rules_only):
        parser.error("--retreat-only cannot be combined with other scenarios")
    if args.rules_only and (args.complete or args.observe_sync or args.disconnect or args.placement_only or
                            args.pkt_lag or args.pkt_loss or args.pkt_jitter):
        parser.error("--rules-only runs isolated fixtures and cannot use network scenario options")
    if args.observe_sync and (args.complete or args.placement_only or args.disconnect):
        parser.error("--observe-sync currently requires the one-battle smoke scenario.")
    if min(args.pkt_lag, args.pkt_jitter, args.pkt_loss) < 0 or args.pkt_loss > 100:
        parser.error("network emulation parameters must be nonnegative, with loss at most 100")
    if args.complete and (args.placement_only or args.disconnect):
        parser.error("--complete cannot be combined with --placement-only or --disconnect")
    if args.placement_only and args.disconnect:
        parser.error("--placement-only cannot be combined with --disconnect")

    checkout = Path(__file__).resolve().parents[1]
    project = checkout / "Skald.uproject"
    engine = args.engine_root / "Engine"
    editor = engine / "Binaries/Win64/UnrealEditor-Cmd.exe"
    diagnostics = checkout / "Saved/Diagnostics"
    diagnostics.mkdir(parents=True, exist_ok=True)
    report_dir = Path(tempfile.mkdtemp(prefix="NetworkMatch-", dir=diagnostics))
    print(f"Logs and report: {report_dir}", flush=True)

    stages = ["LobbyReady", "MatchIdentity", "TerritoryIds", "PlacementEnded"]
    if args.campaign_turns:
        stages.append("CampaignTurnsComplete")
    if args.revolts:
        stages.append("RevoltScenarioComplete")
        if args.natural_revolts:
            stages.append("NeutralScenarioComplete")
            if args.warband_chain:
                stages.extend(("ChainOrder", "WarbandChainComplete"))
    if not args.placement_only:
        stages.append("BattlePreparation")
        if args.disconnect != "preparation":
            stages.extend(("FighterSelectionSubmitted", "BattleLoaded", "BattleRound",
                           "TacticalAttackStarted"))
            if args.disconnect != "clash":
                stages.extend(("BattleReturned", "DiceAgreement"))
        stages.extend(("DisconnectRequested", "AbandonmentDefeat", "AbandonmentVictory", "MenuReturned") if args.disconnect else ("TurnResumed",))
    if args.complete:
        stages = ["LobbyReady", "MatchIdentity", "TerritoryIds", "PlacementEnded",
                  "BattlePreparation", "FighterSelectionSubmitted",
                  "BattleLoaded", "BattleRound", "TacticalAttackStarted", "DiceAgreement",
                  "BattleReconciled", "EliminationObserved", "TerminalResult", "EndScreen", "MenuReturned"]
    if args.five_battles:
        stages = ["LobbyReady", "PlacementEnded", "BattlesReconciled"]
    if args.observe_sync:
        stages.extend(("BattleReportDisplayed", "BattleReportClosed", "PublicStateAgreement"))
    if args.retreat_only:
        stages = ["LobbyReady", "MatchIdentity", "TerritoryIds", "PlacementEnded",
                  "BattlePreparation", "DefenderRetreated"]
    if args.support_hud:
        stages = ["LobbyReady", "MatchIdentity", "TerritoryIds", "PlacementEnded",
                  "BattlePreparation", "FighterSelectionSubmitted", "BattleLoaded",
                  "BattleRound", "SupportHUDReplicated"]
    checkpoints = dict.fromkeys(stages, False)
    processes = []
    failure = None
    observation = {}
    classification = "Passed"
    started = time.monotonic()
    host_markers = client_markers = progress = None
    startup = True
    try:
        if args.package_exe:
            checkpoints.clear()
            with args.package_exe.open("rb") as binary:
                observation["game_executable_sha256"] = hashlib.file_digest(binary, "sha256").hexdigest()
            observation["cycles"] = check_packaged_exit(args.package_exe, report_dir, args.timeout, args.package_cycles)
            if not all(cycle["passed"] for cycle in observation["cycles"]):
                raise RuntimeError("At least one packaged startup/exit cycle failed.")
            return 0
        if args.build:
            dotnet = next((engine / "Binaries/ThirdParty/DotNet").glob("*/win-x64/dotnet.exe"))
            ubt = engine / "Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"
            subprocess.run(
                [str(dotnet), str(ubt), "SkaldEditor", "Win64", "Development",
                 f"-Project={project}", "-NoXGE", "-NoUBTMakefiles",
                 "-MaxParallelActions=4", f"-Log={report_dir / 'Build.log'}"],
                cwd=checkout, check=True,
            )

        if args.rules_only:
            subprocess.run([str(editor), str(project), "-unattended", "-NullRHI", "-NoSound",
                            "-nosplash", *( ["-SkaldFourArmies", "-SkaldFourArmiesOptimized"] if args.four_armies else []),
                            *(["-SkaldChampions"] if args.champions else []),
                            *(["-SkaldArtOfWar"] if args.art_of_war else []),
                            *(["-SkaldRequireOptimized"] if args.require_optimized else []),
                            "-ExecCmds=Automation RunTests Skald.FourArmies" if args.four_armies else "-ExecCmds=Automation RunTests Skald",
                            "-TestExit=Automation Test Queue Empty",
                            f"-ReportExportPath={report_dir}",
                            f"-abslog={report_dir / 'Rules.log'}"], cwd=checkout,
                           check=True, timeout=args.timeout, creationflags=subprocess.CREATE_NO_WINDOW)
            report = json.loads((report_dir / "index.json").read_text(encoding="utf-8-sig"))
            passed = report["succeeded"] + report["succeededWithWarnings"]
            checkpoints.clear()
            observation = {name: report[name] for name in
                           ("succeeded", "succeededWithWarnings", "failed", "notRun", "inProcess")}
            print(f"Rules fixtures: {passed} passed, {report['failed']} failed, {report['notRun']} skipped.", flush=True)
            if not passed or report["failed"] or report["notRun"] or report["inProcess"]:
                raise RuntimeError("The rules fixture run was incomplete or failed.")
            return 0

        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp_socket:
            udp_socket.bind(("127.0.0.1", 0))
            port = udp_socket.getsockname()[1]

        if args.prepare_ddc:
            observation["prepare_seconds"] = prepare_travel(editor, project, report_dir, args.prepare_ddc)

        def launch(role, url):
            log = report_dir / f"{role}.log"
            rendered = args.capture_overview or args.capture_dice or args.capture_council or args.capture_tactical
            width, height = (args.capture_tactical or args.capture_council or args.dice_resolution).split("x")
            rendering = (["-dx12", "-RenderOffscreen", "-windowed", f"-ResX={width}", f"-ResY={height}"]
                         if rendered else ["-NullRHI"])
            if args.four_armies:
                rendering.extend(("-SkaldFourArmies", "-SkaldFourArmiesOptimized"))
                if args.art_of_war:
                    rendering.append("-SkaldArtOfWar")
                    if args.champions:
                        rendering.append("-SkaldChampions")
                    if args.clash_response:
                        rendering.append({"decline": "-SkaldDeclineClash", "timeout": "-SkaldTimeoutClash",
                                          "capture": "-SkaldCaptureClash"}[args.clash_response])
                    if args.clash_guest:
                        rendering.append("-SkaldClashGuest")
                if args.trial_pair:
                    rendering.extend(trial_switches(args.trial_pair))
                    if args.trial_fighters:
                        rendering.extend(trial_profiles(args.trial_pair, args.trial_fighters))
                if args.runebound_omenwood:
                    rendering.append("-SkaldRuneboundOmenwood")
            if args.capture_council:
                rendering.append("-ForceRes")
                rendering.append(f"-SkaldCouncilCapture={report_dir / (role + '-Council')}")
            if args.capture_tactical:
                rendering.extend(("-ForceRes", f"-SkaldTacticalCapture={report_dir / (role + '-Tactical')}"))
            if args.capture_overview:
                rendering.append(f"-SkaldOverviewCapture={report_dir / (role + '-Overview.png')}")
            if args.capture_dice:
                if "-ForceRes" not in rendering:
                    rendering.append("-ForceRes")
                rendering.append(f"-SkaldDiceCapture={report_dir / (role + '-Dice')}")
                if args.camera_check:
                    rendering.append("-SkaldCameraCheck")
                if args.legend_hall_check:
                    rendering.append("-SkaldLegendHallCheck")
                if args.miniature_preview:
                    rendering.append("-SkaldMiniaturePreview")
                if not args.revolts and not args.foundation:
                    rendering.append("-ExecCmds=ShowFlag.AmbientCubemap 0")
            process = subprocess.Popen(
                [str(editor), str(project), url, "-game", *rendering, *([] if args.sound else ["-nosound"]),
                 *([f"-SkaldMenuAddress=127.0.0.1:{port}"] if args.menu_flow else []),
                 *(["-SkaldMenuDeparture"] if args.menu_departure else []),
                 # Keep existing fixed-budget round-two fixtures deterministic.
                 f"-SkaldTestFate={int(os.environ.get('SKALD_TEST_FATE', '30'))}",
                 *([f"-SkaldTestNextFate={4 if int(os.environ.get('SKALD_TEST_FATE', '30')) == 30 else 30}"] if args.campaign_turns and int(os.environ.get('SKALD_TEST_FATE', '30')) else []),
                 "-unattended", "-nop4", "-nosplash",
                 *([f"-SkaldRuntimeProfile={report_dir / (role + 'Profile')}", "-csvGpuStats"]
                   if args.runtime_profile and rendered else []),
                 *([] if rendered and not args.prepare_ddc else ["-ddc=NoZenLocalFallback"]),
                 *([f"-LocalDataCachePath={args.prepare_ddc.resolve()}"] if args.prepare_ddc else []),
                 "-LogCmds=LogNet Log,LogNetTraffic Warning,LogNetDormancy Warning" +
                 (",LogTemp Verbose" if args.clash_route_trace else ""),
                 f"-port={port}", f"-SkaldNetworkMatch={role}", f"-abslog={log}",
                 *(["-SkaldCompleteMatch", "-SkaldHeadlessPresentation"] if args.complete else []),
                 *(["-SkaldAutoDeploy"] if args.auto_deploy else []),
                 *(["-SkaldReverseChoices"] if args.reverse_choices else []),
                 *(["-SkaldArtifactRun"] if args.artifacts else []),
                 *([f"-SkaldArtifactFixtureSlot=Automation_Artifact_{report_dir.name}"]
                   if role == "Host" and ((args.artifacts and args.capture_council) or
                                          (args.tactical_artifacts and args.natural_revolts)) else []),
                 *(["-SkaldWithdrawalRun"] if args.withdrawal else []),
                 *(["-SkaldMultiRefuge"] if args.multi_refuge else []),
                 *(["-SkaldForestChain"] if args.forest_chain else []),
                 *(["-SkaldArenaNeutral"] if args.arena_neutral else []),
                 *(["-SkaldMarchTerrain"] if args.foundation else []),
                 *([f"-SkaldRouteDump={report_dir / role}"] if args.natural_revolts and args.champions else []),
                 *(["-SkaldWarbandChain"] if args.warband_chain else []),
                 *(["-SkaldTacticalArtifacts"] if args.tactical_artifacts else []),
                 *(["-SkaldEngineeringRun"] if args.engineering else []),
                 *(["-SkaldMaritimeRun"] if args.maritime else []),
                 *(["-SkaldAtlasRun"] if args.atlas else []),
                 *(["-SkaldCampaignTurns"] if args.campaign_turns else []),
                 *([f"-SkaldContinuityGate={report_dir / 'OpenNeutralAttack'}"] if args.natural_revolts else []),
                 *(["-SkaldRevoltScenario", "-ExecCmds=" +
                    ("skald.VerifyMarch 1,skald.ApproachFilter 2," if args.foundation else "") +
                    ("sg.ShadowQuality 1,sg.GlobalIlluminationQuality 1,sg.ReflectionQuality 1,sg.TextureQuality 1,"
                     if args.shared_gpu else "") +
                    "t.MaxFPS 60" + (",ShowFlag.AmbientCubemap 0" if args.capture_tactical else "")]
                   if args.revolts else []),
                 *(["-SkaldRetreatOnly"] if args.retreat_only else []),
                 *(["-SkaldObserveSync"] if args.observe_sync else []),
                 *(["-SkaldOmenwoodSupport"] if args.omenwood_support else []),
                 *([f"-SkaldSupportHUD={args.support_hud}"] if args.support_hud else []),
                 *(["-SkaldDiceFairness"] if args.dice_fairness and role == "Host" else []),
                 f"-PktLag={args.pkt_lag}", f"-PktLoss={args.pkt_loss}", f"-PktJitter={args.pkt_jitter}",
                 *([f"-SkaldNetworkDisconnect={args.disconnect}"] if args.disconnect else [])],
                cwd=checkout, creationflags=subprocess.CREATE_NO_WINDOW,
            )
            processes.append(process)
            return log

        lobby_map = "/Game/Blueprints/Maps/Skald_Lobby"
        host_log = launch("Host", lobby_map if args.menu_flow else lobby_map + "?listen")
        wait_for(processes, time.monotonic() + args.startup_timeout, "Listen server startup timed out.",
                 lambda: find_marker(host_log, rf"GameNetDriver.*listening on port {port}\b"))
        startup = False
        if args.menu_flow:
            wait_for(processes, time.monotonic() + args.startup_timeout, "Host menu configuration timed out.",
                     lambda: find_marker(host_log, r"\[NetworkMatch\] MenuConfigured"))
        client_log = launch("Client", lobby_map if args.menu_flow else f"127.0.0.1:{port}")
        deadline = time.monotonic() + args.timeout
        natural_markers = {path: MatchMarkers(path) for path in (host_log, client_log)} if args.natural_revolts else {}

        def natural_checkpoint(logs, pattern):
            for peer in natural_markers.values():
                peer.update()
                if peer.values("TacticalStall"):
                    raise ProgressStalled(f"Tactical progression watchdog: {peer.values('TacticalStall')[-1]}")
            return all(any(re.search(pattern, line) for line in natural_markers[path].lines) for path in logs)

        if args.complete or args.retreat_only:
            host_markers = MatchMarkers(host_log)
            client_markers = MatchMarkers(client_log)
            if args.complete:
                progress = MatchProgress(args.idle_timeout)

            def check_progress():
                reached = observe_complete_match(host_markers, client_markers, checkpoints, args.retreat_only)
                if progress and not reached:
                    progress.update(host_markers)
                return reached

            try:
                wait_for(processes, deadline, "Complete-match validation ended before all checkpoints.",
                         check_progress)
            except RuntimeError as error:
                missing = ", ".join(name for name, reached in checkpoints.items() if not reached)
                raise type(error)(f"{error} Missing: {missing}") from error
        for checkpoint in (() if args.complete or args.retreat_only else checkpoints):
            pattern = rf"\[NetworkMatch\] {checkpoint}\b"
            logs = (host_log, client_log)
            if checkpoint == "LobbyReady":
                logs = (host_log,)
                pattern = r"ProcessServerTravel: /Game/Blueprints/Maps/L_PersistentRoot"
            elif checkpoint in ("TacticalAttackStarted", "EliminationObserved"):
                if checkpoint == "EliminationObserved":
                    pattern = r"\[MatchElimination\]"
                logs = (host_log,)
            elif args.disconnect and checkpoint in ("AbandonmentDefeat", "AbandonmentVictory", "MenuReturned"):
                logs = (host_log,)
                if checkpoint == "AbandonmentDefeat":
                    pattern = r"\[MatchAbandonment\] Player=\d+ Result=Defeat"
                elif checkpoint == "AbandonmentVictory":
                    pattern = r"\[NetworkMatch\] TerminalResult Winner=[1-9]\d* Outcome=Victory"
            elif checkpoint == "DisconnectRequested":
                logs = (client_log,)
            elif checkpoint == "DiceAgreement":
                pattern = r"\[NetworkMatch\] Dice RollId=(\S+) Values=([1-6](?:,[1-6])*)"
                rolls = [
                    set(re.findall(pattern, log.read_text(encoding="utf-8", errors="replace")))
                    for log in logs
                ]
                common = rolls[0] & rolls[1]
                if args.observe_sync:
                    host_text = host_log.read_text(encoding="utf-8", errors="replace")
                    attack_ids = set(re.findall(r"TriggerManualAttackRoll: Awaiting dice arena completion \(RollId=(\S+),", host_text))
                    agreed = {roll_id for roll_id, _ in common if roll_id in attack_ids}
                    if len(agreed) < 2:
                        raise RuntimeError("Fewer than two distinct synchronized tactical attack rolls.")
                    if not re.search(r"\[NetworkMatch\] AttackPresentationCompleted Count=[2-9]\d*", host_text):
                        raise RuntimeError("Two attack presentations did not complete before the smoke battle ended.")
                    if "Attack presentation timed out" in host_text:
                        raise RuntimeError("Attack presentation required watchdog recovery.")
                elif not common:
                    raise RuntimeError("Host and client did not record an identical tactical dice roll.")
            if checkpoint == "PublicStateAgreement":
                markers = [MatchMarkers(path) for path in logs]
                for peer in markers:
                    peer.update()
                samples = [peer.values("SyncReturn") for peer in markers]
                observation = {"host_samples": samples[0], "client_samples": samples[1],
                               "host_traffic": markers[0].values("Traffic"),
                               "client_traffic": markers[1].values("Traffic")}
                if not (set(samples[0]) & set(samples[1])):
                    raise RuntimeError("Public state did not converge across the sampled overworld return.")
                checkpoints[checkpoint] = True
            if checkpoint != "DiceAgreement" and not checkpoints[checkpoint]:
                expected_processes = processes[:1] if args.disconnect else processes
                wait_for(expected_processes, deadline, f"Required processes did not reach {checkpoint}.",
                         lambda: natural_checkpoint(logs, pattern) if args.natural_revolts else
                         all(find_marker(log, pattern) for log in logs))
            # BattleReturned marks the first visible overview frame. During
            # streaming, ownership and the final army counts may still be in
            # flight. The observation run compares settled public samples
            # at PublicStateAgreement instead of comparing these first frames.
            compare_initial_return = checkpoint == "BattleReturned" and not args.observe_sync
            if compare_initial_return or checkpoint in ("TerritoryIds", "BattleRound", "TurnResumed", "BattleReportDisplayed"):
                comparison = pattern + r" ([^\r\n]+)"
                values = [find_marker(log, comparison).group(1) for log in logs]
                if values[0] != values[1]:
                    raise RuntimeError(f"{checkpoint} disagreed between host and client: {values}")
            checkpoints[checkpoint] = True
            if args.natural_revolts and checkpoint == "RevoltScenarioComplete":
                (report_dir / "OpenNeutralAttack").touch(exist_ok=False)
            if args.warband_chain and checkpoint == "ChainOrder":
                (report_dir / "OpenNeutralAttackChain").touch(exist_ok=False)
            print(f"Passed {checkpoint}", flush=True)
        if args.tabletop or find_marker(host_log, r"SKALD_OPEN deal "):
            if __package__:
                from .verify_tabletop_opening import verify
            else:
                from verify_tabletop_opening import verify
            with host_log.open(encoding="utf-8-sig", errors="replace") as source:
                batches, opener = verify(source, reverse=args.reverse_choices)
            if args.auto_deploy:
                auto_ids = re.findall(r"SKALD_AUTO setup (\d+) reserve (\d+)", host_log.read_text(encoding="utf-8", errors="replace"))
                if len(auto_ids) != 2 or len({pid for pid, _ in auto_ids}) != 2 or any(int(n) != 64 for _, n in auto_ids):
                    raise RuntimeError(f"Expected two manual five-point openings followed by auto deployment, got {auto_ids}")
                observation["auto_deploy"] = auto_ids
            seat_ids = []
            for peer in (host_log, client_log):
                match = find_marker(peer, r"\[NetworkMatch\] TerritoryIds ([0-9,]+)")
                if not match:
                    raise RuntimeError("Missing replicated territory identifiers")
                seat_ids.append([int(value) for value in match.group(1).split(",")])
            if seat_ids[0] != seat_ids[1] or len(set(seat_ids[0])) != 42 or len(seat_ids[0]) != 42:
                raise RuntimeError("Tabletop territory IDs differ or are incomplete")
            observation["tabletop"] = dict(batches=batches, opener=opener,
                                            reverse_choices=args.reverse_choices)
            print(f"Verified tabletop opening with {batches} batches and player {opener} first.")
        if args.atlas:
            raw_peers = [peer.read_text(encoding="utf-8", errors="replace") for peer in (host_log, client_log)]
            atlas_pattern = r"\[NetworkMatch\] AtlasLayout Stage=(\w+) Sites=42 Capitals=6 Immediate=83 Ocean=1 Positions=([^\r\n]+)"
            layouts = [dict(re.findall(atlas_pattern, raw)) for raw in raw_peers]
            required = ["Opening"] + ([] if args.placement_only else ["Return"])
            pins = re.findall(r'\{"([^"\r\n]+)",(\d+),(\d+)\}', (checkout / "Source/Skald/PrintedAtlas.h").read_text(encoding="utf-8"))
            if len(pins) != 42:
                raise RuntimeError("Printed atlas pin count differs from canonical count")
            frame = re.search(r"\[PrintedAtlas\].*?42 anchors via (?:UV0|XY bounds)\. Corner=X=([-.\d]+) Y=([-.\d]+) Z=([-.\d]+) U=X=([-.\d]+) Y=([-.\d]+) Z=([-.\d]+) V=X=([-.\d]+) Y=([-.\d]+) Z=([-.\d]+)", raw_peers[0])
            if not frame:
                raise RuntimeError("Missing measured atlas surface transform")
            cx, cy, _, ux, uy, _, vx, vy, _ = map(float, frame.groups())
            max_error = 0.
            for stage in required:
                if any(stage not in peer for peer in layouts):
                    raise RuntimeError(f"Missing canonical atlas layout at {stage}")
                rows = [[row.split(":") for row in peer[stage].split(",")] for peer in layouts]
                if any(len(peer) != 42 for peer in rows):
                    raise RuntimeError("Missing atlas territory")
                for idx, (host, client) in enumerate(zip(*rows)):
                    if host[:2] != client[:2] or int(host[0]) != idx:
                        raise RuntimeError("Printed atlas stable identity disagreement")
                    _, x, y = pins[idx]
                    expected = (cx + ux*int(x)/1250 + vx*int(y)/937.5, cy + uy*int(x)/1250 + vy*int(y)/937.5)
                    for row in (host, client):
                        error = max(abs(float(row[2])-expected[0]), abs(float(row[3])-expected[1]))
                        max_error = max(max_error,error)
                        if error > 1.5:
                            raise RuntimeError(f"Atlas anchor {pins[idx][0]} at {stage} differs by {error:.2f} units")
                    if abs(float(host[4])-float(client[4])) > 1.5:
                        raise RuntimeError("Atlas vertical position differs between peers")
            if args.capture_council and any("AtlasUI NorthConfirmed TokensSelected RouteCardsVerified" not in raw for raw in raw_peers):
                raise RuntimeError("Missing rendered Atlas widget interaction on one seat")
            observation["atlas"] = dict(territories=42, capitals=6, connections=84, immediate=83, max_xy_error=max_error, stages=required)
        if args.art_of_war:
            for peer in (host_log, client_log):
                if args.champions and not find_marker(peer, r"\[Champions\] Battle feats enabled"):
                    raise RuntimeError(f"Champion rules absent on {peer.name}")
                if not find_marker(peer, r"\[ArtOfWar\] Measured combat enabled"):
                    raise RuntimeError(f"Measured combat absent on {peer.name}")
            if args.camera_check and not find_marker(host_log, r"\[ArtOfWar\] Attack "):
                raise RuntimeError("Camera run did not resolve a measured basic attack")
            if args.champions and args.camera_check:
                observation["champion_awards"] = compare_champion_awards(
                    host_log.read_text(encoding="utf-8", errors="replace"),
                    client_log.read_text(encoding="utf-8", errors="replace"),
                )
            if args.clash_response:
                host_events = host_log.read_text(encoding="utf-8", errors="replace")
                answers = re.findall(r"\[Clash\] Source=\S+ Victim=\S+ Choice=([1-5]) Accept=([01])", host_events)
                expected = "1" if args.clash_response == "capture" else "0"
                if not answers or any(answer != expected for _, answer in answers):
                    raise RuntimeError(f"Missing or unexpected Clash answers: {answers}")
                if "[Clash] Wrong side probe rejected=1" not in host_events:
                    raise RuntimeError("No unauthorized Clash probe was rejected")
                if args.clash_response == "timeout" and "[Clash] Expired Choice=" not in host_events:
                    raise RuntimeError("No Clash offer reached the server timeout")
                shots = sorted(path.name for path in report_dir.glob("*-Dice-Clash.png")) if args.clash_response == "capture" else []
                if args.clash_response == "capture" and not shots:
                    raise RuntimeError("No visible Clash prompt was captured")
                if args.clash_guest and args.clash_response == "capture" and "Client-Dice-Clash.png" not in shots:
                    raise RuntimeError("No visible guest Clash prompt was captured")
                observation["clash"] = dict(answers=answers, screenshots=shots)
        if args.trial_pair:
            for peer, expected in zip((host_log, client_log), TRIAL_PAIRS[args.trial_pair]):
                validate_army_identity(peer.read_text(encoding="utf-8", errors="replace"), expected)
            observation["trial_pair"] = args.trial_pair
            if args.trial_fighters:
                for peer, order in ((host_log, args.trial_fighters), (client_log, args.trial_fighters[::-1])):
                    verify_trial_pawns(peer.read_text(encoding="utf-8", errors="replace"), *order)
                observation["trial_fighters"] = args.trial_fighters
        if args.runebound_omenwood:
            for peer, expected in ((host_log, 3), (client_log, 4)):
                validate_army_identity(peer.read_text(encoding="utf-8", errors="replace"), expected)
        if args.revolts:
            texts = [peer.read_text(encoding="utf-8", errors="replace") for peer in (host_log, client_log)]
            host = texts[0]
            if len(re.findall(r"\[RevoltFixture\] supplied Site=", host)) != 3:
                raise RuntimeError("Expected three distinct controlled revolt checks")
            if len(re.findall(r"\[Revolt\].* = .*LOYAL", host)) != 1 or len(re.findall(r"\[Revolt\].* = .*REVOLT", host)) != 2:
                raise RuntimeError("Expected one loyal result and two successful checks")
            final, public = [], []
            for raw in texts:
                match = re.search(r"\[NetworkMatch\] RevoltFinal ([^\r\n]+)", raw)
                snapshot = re.search(r"\[NetworkMatch\] RevoltPublicState ([^\r\n]+)", raw)
                identity = re.search(r"\[NetworkMatch\] MatchIdentity PlayerId=(\d+) Faction=(\d+)", raw)
                returned = re.search(r"\[NetworkMatch\] RevoltBattleReturned Faction=(\d+) Phase=(\d+)", raw)
                if not all((match, snapshot, identity, returned)) or returned.group(1) != identity.group(2):
                    raise RuntimeError("Missing restored campaign faction or final revolt state")
                final.append(match.group(1))
                public.append(snapshot.group(1))
            if final[0] != final[1] or public[0] != public[1]:
                raise RuntimeError("Revolt outcomes or public state differ between peers")
            rolls = [set(re.findall(r"\[NetworkMatch\] Dice RollId=(\S+) Values=([1-6](?:,[1-6])*)", raw)) for raw in texts]
            if not rolls[0] & rolls[1]:
                raise RuntimeError("No common authoritative tactical dice outcome")
            observation["revolts"] = {"checks":3,"loyal":1,"rising":2,"matching_state":True,"final":final[0],"matching_rolls":len(rolls[0]&rolls[1])}
            if args.natural_revolts:
                initial = texts
                if args.warband_chain:
                    initial = ["[NetworkMatch] NaturalStart ".join(raw.split("[NetworkMatch] NaturalStart ")[:3]) for raw in texts]
                    observation["chain"] = verify_chain(*texts)
                    if args.withdrawal:
                        observation["withdrawal"] = verify_withdrawal(*texts)
                        if args.multi_refuge:
                            options = [int(n) for raw in texts for n in re.findall(
                                r"\[NetworkMatch\] RefugeSelection Player=\d+ Site=[1-9]\d* Choices=(\d+)", raw)]
                            observation["withdrawal"]["defender_choices"] = options
                            if len(options) != 1 or options[0] < 2:
                                raise RuntimeError("No multi-destination withdrawal exercised on this layout")
                        if args.forest_chain:
                            observation["forest_chain"] = verify_forest_chain(
                                *texts, foundation=args.foundation, arena_neutral=args.arena_neutral)
                observation["continuity"] = verify_continuity(*initial)
                observation["warband"] = verify_warband(*initial)
                battle_fates = [re.findall(r"\[NetworkMatch\] BattleFate Card=(\d+) Suppressed=(\d+)", raw) for raw in texts]
                return_fates = [re.findall(r"\[NetworkMatch\] ReturnedFate Round=(\d+) Card=(\d+) Draws=(\d+)", raw) for raw in texts]
                if not battle_fates[0] or battle_fates[0] != battle_fates[1] or not return_fates[0] or return_fates[0] != return_fates[1]:
                    raise RuntimeError("Battle Fate or restored public history diverged")
                if any(int(card) == 21 and suppressed != "1" or int(card) != 21 and suppressed != "0" for card, suppressed in battle_fates[0]):
                    raise RuntimeError("Artifact suppression disagrees with battle Fate")
                if len(set(return_fates[0])) != 1:
                    raise RuntimeError("Fate changed between battles in the same campaign round")
                observation["battle_fates"] = {"battle_cards": battle_fates[0], "returns": return_fates[0]}
                if args.maritime:
                    pattern = r"\[NetworkMatch\] MaritimeReturn From=(\d+) To=(\d+) SourceBoats=1 TargetBoats=0"
                    returns = [re.findall(pattern, raw) for raw in texts]
                    seed = re.findall(r"\[NetworkMatch\] MaritimeSeed From=(\d+) To=(\d+) Boats=1", texts[0])
                    if not seed or returns != [seed, seed] or "[Maritime] Harbour=" not in texts[0]:
                        raise RuntimeError("Missing agreed ordinary sea return, stationary ferry or Harbour selection")
                    observation["maritime"] = dict(route=seed[0], ferry_stationary=True)
                if args.tactical_artifacts:
                    observation["carrier"] = verify_tactical_artifacts(initial, observation["continuity"]["conquest"])
                    if not any("[ArtifactStandalone] Postbattle fixture saved" in log for log in texts):
                        raise RuntimeError("Missing validated postbattle fixture")
                if args.capture_tactical:
                    dimensions = tuple(map(int, args.capture_tactical.split("x")))
                    captures = list(report_dir.glob("*-Tactical-*.png"))
                    if not any(path.name.endswith("-Planning.png") for path in captures) or not any(
                            "[NetworkMatch] ArtifactUI PlanningConfirmed" in log for log in texts):
                        raise RuntimeError("Missing rendered carrier planning or widget lock-in")
                    for path in captures:
                        with path.open("rb") as stream:
                            header = stream.read(24)
                        if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != dimensions:
                            raise RuntimeError(f"Wrong tactical capture dimensions: {path.name}")
                    observation["tactical_captures"] = sorted(path.name for path in captures)
            else:
                withdrawals = re.findall(r"\[CapitalWithdrawal\] Site=(\d+) Destination=(\d+) Regulars=(\d+) Garrison=(\d+) Rebels=(\d+)", host)
                if len(withdrawals) != 1 or withdrawals[0][2:] != ("4", "10", "7"):
                    raise RuntimeError("Capital partial withdrawal did not preserve the ten-point garrison and original rebel budget")
                site, destination, regulars, guard, rebels = map(int, withdrawals[0])
                if site == destination:
                    raise RuntimeError("Capital withdrawal destination must differ from the capital")
                observation["revolts"]["capital_withdrawal"] = dict(site=site, destination=destination,
                    regulars=regulars, garrison=guard, rebels=rebels)
            print("Verified controlled revolt checks, tactical return, faction restoration and synchronized reinforcement.", flush=True)
        if args.campaign_turns:
            expected_players = set()
            fate_cards = set()
            grants = {}
            disconnected_probes = 0
            for peer in (host_log, client_log):
                text = peer.read_text(encoding="utf-8", errors="replace")
                identity = re.search(r"\[NetworkMatch\] MatchIdentity PlayerId=(\d+)", text)
                if not identity:
                    raise RuntimeError("Missing campaign identity")
                expected_players.add(int(identity.group(1)))
                player = int(identity.group(1))
                finished = re.findall(r"\[NetworkMatch\] CampaignRoundFinished Player=(\d+) Round=(\d+) Used=(\d+)", text)
                if finished != [(str(player), "1", "3"), (str(player), "2", "3" if args.engineering else "2" if args.artifacts else "0")]:
                    raise RuntimeError(f"Campaign action budget did not match for player {player}: {finished}")
                if text.count("Move request failed: Invalid troop count for movement") < 2 or "Move request failed: No end-of-turn actions available." not in text:
                    raise RuntimeError(f"Missing authoritative rejection feedback for player {player}")
                if "Move request failed: You can only move troops during your turn" not in text:
                    raise RuntimeError(f"Missing out-of-turn movement rejection for player {player}")
                if "CampaignDisconnectedRouteTested" in text:
                    if "Move request failed: Selected territories must be connected by a friendly path" not in text:
                        raise RuntimeError(f"Missing disconnected-route rejection for player {player}")
                    disconnected_probes += 1
                grant_rows = [(int(pid), int(round_number), int(actual), int(expected)) for pid, round_number, actual, expected in
                              re.findall(r"\[NetworkMatch\] CampaignGrant Player=(\d+) Round=(\d+) Actual=(\d+) Expected=(\d+)", text)]
                if len(grant_rows) != 2 or [(pid, round_number) for pid, round_number, _, _ in grant_rows] != [(player, 1), (player, 2)] or any(actual != expected for _, _, actual, expected in grant_rows):
                    raise RuntimeError(f"Campaign income differed for player {player}: {grant_rows}")
                draws = re.findall(r"\[NetworkMatch\] Fate Round=(\d+) Card=(\d+) Draws=(\d+)", text)
                if len(draws) != 2 or draws[0] != ("1", "0", "0") or draws[1][::2] != ("2", "1"):
                    raise RuntimeError(f"Invalid Fate timing for player {player}: {draws}")
                card = int(draws[1][1])
                requested = int(os.environ.get("SKALD_TEST_FATE", "30"))
                if not 1 <= card <= 30 or (requested and card != requested):
                    raise RuntimeError(f"Unexpected round-two Fate {card} for player {player}")
                fate_cards.add(card)
                if len(fate_cards) > 1:
                    raise RuntimeError("Campaign Fate differs between peers")
                grants[player] = [actual for _, _, actual, _ in grant_rows]
            if len(expected_players) != 2 or opener not in expected_players:
                raise RuntimeError("Campaign seats did not match the chosen opener")
            other = next(player for player in expected_players if player != opener)
            expected_turns = [(opener, 1), (other, 1), (opener, 2), (other, 2), (opener, 3)]
            finals = []
            for peer in (host_log, client_log):
                text = peer.read_text(encoding="utf-8", errors="replace")
                turns = [(int(player), int(round_number)) for player, round_number in re.findall(r"\[NetworkMatch\] CampaignTurnObserved Player=(\d+) Round=(\d+)", text)]
                if turns != expected_turns:
                    raise RuntimeError(f"Campaign turn sequence disagreed: {turns}")
                final = re.search(r"\[NetworkMatch\] CampaignFinal ([^\r\n]+)", text)
                if not final:
                    raise RuntimeError("Missing final campaign state")
                finals.append(final.group(1))
            if finals[0] != finals[1]:
                raise RuntimeError("Final campaign state disagreed across peers")
            armies = dict.fromkeys(expected_players, 0)
            for territory in finals[0].split(" Territories=", 1)[1].split(","):
                _, owner, points, *_ = territory.split(":")
                armies[int(owner)] += int(points)
            if any(armies[player] != 120 + sum(grants[player]) for player in expected_players):
                raise RuntimeError(f"Campaign troops do not reconcile with the issued grants: {armies}, {grants}")
            if args.artifacts:
                observation["artifacts"] = verify_artifacts(
                    [peer.read_text(encoding="utf-8", errors="replace") for peer in (host_log, client_log)],
                    expected_players)
            if args.engineering:
                observation["engineering"] = verify_engineering(
                    [peer.read_text(encoding="utf-8", errors="replace") for peer in (host_log, client_log)],
                    expected_players)
                if args.tactical_artifacts:
                    observation["deliveries"] = verify_tactical_artifacts(
                        [peer.read_text(encoding="utf-8", errors="replace") for peer in (host_log, client_log)])
            if args.capture_council:
                dimensions = tuple(map(int, args.capture_council.split("x")))
                captures = []
                for role, log in (("Host", host_log), ("Client", client_log)):
                    for marker in ("Round=2 RevealAndChronicleVerified", "Round=3 HistoryNavigationVerified"):
                        if not find_marker(log, rf"\[NetworkMatch\] FateUI {marker}\b"):
                            raise RuntimeError(f"{role} did not exercise Fate UI: {marker}")
                    for action in (() if args.artifacts else ("ConstructionConfirmed", "BaggageConfirmed")):
                        if not find_marker(log, rf"\[NetworkMatch\] CouncilUI {action}\b"):
                            raise RuntimeError(f"{role} did not confirm {action} through the widget")
                    for kind in (("Reliquary", "SearchMiss", "ReliquaryFound") if args.artifacts else
                                 ("Open", "Next", "Selected", "BaggageZero", "BaggageLoaded")) + ("FateReveal", "FateChronicle", "FateEarlier", "FateLater"):
                        path = report_dir / f"{role}-Council-{kind}.png"
                        with path.open("rb") as stream:
                            header = stream.read(24)
                        if len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != dimensions:
                            raise RuntimeError(f"Wrong rendered capture dimensions: {path.name}")
                        captures.append(path.name)
                observation["council_captures"] = captures
            observation["campaign_turns"] = {"turn_order": expected_turns, "rounds_completed": 2, "legal_fortifications_per_seat": 4 if args.engineering else 3, "locked_arrival_rejected": True, "fourth_action_rejected": True, "out_of_turn_rejected": True, "invalid_amount_rejected": True, "disconnected_route_probes": disconnected_probes, "grants": grants, "final_armies": armies, "final_state": finals[0]}
            observation["fate"] = {"round_one": 0, "round_two": next(iter(fate_cards))}
            print("Verified both campaign rounds, fortification limits and final public state.", flush=True)
        if args.menu_departure:
            for marker in ("GuestLobbyLeaveClicked", "GuestLobbyReturned"):
                if not find_marker(client_log, rf"\[NetworkMatch\] {marker}"):
                    raise RuntimeError(f"Guest lobby departure did not demonstrate {marker}")
            observation["guest_lobby_departure"] = "Guest left, returned locally and rejoined surviving host"
        if args.support_hud:
            captures = [report_dir / f"{role}-Dice-Support.png" for role in ("Host", "Client")]
            if not all(path.is_file() for path in captures):
                raise RuntimeError("Both peers must capture the support order picker")
            if args.omenwood_support:
                for peer in (host_log, client_log):
                    if not find_marker(peer, rf"\[NetworkMatch\] OmenwoodSupport Mode={args.support_hud} Recipients=1"):
                        raise RuntimeError(f"Missing Omenwood recipient evidence in {peer.name}")
                observation["omenwood_support"] = args.support_hud
            observation["support_captures"] = [path.name for path in captures]
        elif args.capture_dice:
            captures = [report_dir / f"{role}-Dice-{kind}.png" for role in ("Host", "Client") for kind in ("Initiative", "Attack")]
            missing = [path.name for path in captures if not path.is_file()]
            if missing:
                raise RuntimeError(f"Missing rendered dice captures: {', '.join(missing)}")
            observation["dice_captures"] = [path.name for path in captures]
        if args.camera_check:
            captures = [report_dir / f"{role}-Dice-Camera-{stage}.png"
                        for role in ("Host", "Client") for stage in ("Deployment", "Waiting", "Handoff", "Restored")]
            if not all(path.is_file() for path in captures):
                raise RuntimeError("Missing required Argoth camera screenshots")
            for log in (host_log, client_log):
                if not find_marker(log, r"\[NetworkMatch\] BattleLoaded From=6 To=7"):
                    raise RuntimeError("Argoth camera fixture did not enter the expected battle")
            observation["camera_captures"] = [path.name for path in captures]
        if args.miniature_preview:
            for log in (host_log, client_log):
                if args.four_armies:
                    if not find_marker(log, r"\[NetworkMatch\] Verified [0-9]+ native tabletop bindings"):
                        raise RuntimeError("Unverified native tabletop models")
                    continue
                for asset in ("SM_KIN_03", "SM_IRN_03"):
                    if not find_marker(log, rf"\[NetworkMatch\] TabletopMiniature .*Mesh={asset}"):
                        raise RuntimeError(f"Missing tabletop miniature {asset}")
            closeups = [report_dir / f"{role}-Dice-Camera-MiniatureCloseup.png" for role in ("Host", "Client")]
            if not all(path.is_file() for path in closeups):
                raise RuntimeError("Missing tabletop miniature closeups")
            observation["miniature_closeups"] = [p.name for p in closeups]
        if args.legend_hall_check:
            captures = [report_dir / f"{role}-Dice-Camera-LegendHall.png" for role in ("Host", "Client")]
            if not all(path.is_file() for path in captures):
                raise RuntimeError("Missing Hall of Legends captures")
            observation["legend_hall_captures"] = [path.name for path in captures]
    except (OSError, RuntimeError, StopIteration, subprocess.SubprocessError, ValueError, KeyError) as error:
        failure = str(error) or "Bundled Windows x64 .NET SDK is missing."
        if isinstance(error, BudgetExceeded) and not startup:
            classification = "Execution budget exceeded"
        elif isinstance(error, (OSError, BudgetExceeded)):
            classification = "Environment failure"
        else:
            classification = "Test infrastructure failure"
    finally:
        process_status = []
        for role, process in reversed(list(zip(("Host", "Client"), processes))):
            stopped_by_runner = process.poll() is None
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=10)
            process_status.append({"role": role, "pid": process.pid, "exit_code": process.returncode,
                                   "stopped_by_runner": stopped_by_runner})
        if host_markers and client_markers:
            host_markers.update()
            client_markers.update()
            observation.update({
                "participants": [peer.values("MatchIdentity") for peer in (host_markers, client_markers)],
                "certified_battles": certified_battles(host_markers, client_markers),
                "host_battle_returns": host_markers.values("BattleCommitted"),
                "strategic_turns": [len(peer.values("StrategicTurn")) for peer in (host_markers, client_markers)],
                "retreats": [peer.values("DefenderRetreated") for peer in (host_markers, client_markers)],
                "tactical_attacks": sum("[Battle] Attack resolved:" in line for line in host_markers.lines),
                "unconfirmed_actions": [peer.values("TacticalUnconfirmed") for peer in (host_markers, client_markers)],
                "strategic_rejection_messages": [
                    line for peer in (host_markers, client_markers) for line in peer.lines
                    if "Reinforcements can only be placed" in line or "Move request failed:" in line
                ],
                "dice_physical_submissions": sum("allPhysical=1" in line for line in host_markers.lines),
                "dice_numeric_recoveries": sum("allPhysical=0" in line for line in host_markers.lines),
                "terminal_results": [peer.values("TerminalResult") for peer in (host_markers, client_markers)],
                "eliminations": [line for line in host_markers.lines if "[MatchElimination]" in line],
                "tactical_stalls": host_markers.values("TacticalStall"),
                "last_strategic_wait": [peer.values("StrategicWait")[-1:] for peer in (host_markers, client_markers)],
                "strategic_movement_requests": [peer.values("StrategicMoveRequested") for peer in (host_markers, client_markers)],
            })
            if progress:
                observation["progress"] = {"stage": progress.stage, "events": progress.events,
                                           "stage_seconds_between_events": progress.stage_seconds,
                                           "seconds_since_event": time.monotonic() - progress.last}
        if args.dice_fairness:
            fairness = MatchMarkers(report_dir / "Host.log")
            fairness.update()
            records = [line.partition("[DiceFairness] ")[2].strip() for line in fairness.lines
                       if "[DiceFairness] " in line]
            physical_records = [record for record in records if " Mode=Physical " in record]
            counts = dict.fromkeys(range(1, 7), 0)
            for record in physical_records:
                if faces := re.search(r" Faces=([1-6](?:,[1-6])*)\b", record):
                    for face in faces[1].split(","):
                        counts[int(face)] += 1
            observation["dice_fairness"] = {
                "records": records, "physical_face_counts": counts,
                "recovery_rolls": sum(" Mode=Recovery " in record for record in records),
                "numeric_rolls": sum(" Mode=Numeric " in record for record in records)
            }
        if args.champions:
            observation["return_diagnostics"] = {
                role: continuity_evidence(path.read_text(encoding="utf-8", errors="replace"))
                for role in ("Host", "Client") if (path := report_dir / (role + ".log")).is_file()
            }
            observation["routes"] = {
                role: route_evidence(path.read_text(encoding="utf-8", errors="replace"))
                for role in ("Host", "Client") if (path := report_dir / (role + ".log")).is_file()
            }
        report = {"passed": failure is None, "execution": ("packaged DirectX 12 offscreen" if args.package_exe
                                                            else "same-machine DirectX 12 offscreen Development Editor" if args.capture_overview or args.capture_dice or args.capture_council or args.capture_tactical
                                                            else "same-machine headless Development Editor"),
                  "classification": classification, "run_id": report_dir.name,
                  "runtime_seconds": time.monotonic() - started,
                  "budgets_seconds": {"startup": args.startup_timeout, "overall": args.timeout, "idle": args.idle_timeout},
                  "processes": process_status, "engine_root": str(args.engine_root),
                  "shared_gpu": args.shared_gpu,
                  "five_battles": args.five_battles,
                  "rules_only": args.rules_only, "retreat_only": args.retreat_only,
                  "complete": args.complete, "disconnect": args.disconnect, "capture_overview": args.capture_overview, "capture_dice": args.capture_dice,
                  "camera_check": args.camera_check,
                  "capture_council": args.capture_council,
                  "capture_tactical": args.capture_tactical,
                  "multi_refuge": args.multi_refuge, "runtime_profile": args.runtime_profile,
                  "failure": failure, "checkpoints": checkpoints, "observation": observation,
                  "emulation": {"lag_ms": args.pkt_lag, "loss_pct": args.pkt_loss, "jitter_ms": args.pkt_jitter}}
        (report_dir / "Report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    if failure:
        print(failure, flush=True)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
