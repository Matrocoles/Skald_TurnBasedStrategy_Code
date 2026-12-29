"""Summarize host physics and optionally compare independent network roll observations."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def compare_peers(host_lines, client_lines):
    """Compare the complete ordered stream. Empty or duplicated evidence cannot pass."""
    marker = re.compile(r"\[NetworkMatch\] Dice RollId=([0-9a-fA-F-]+) Values=([1-6](?:,[1-6])*)(?=\s|$)")

    def collect(lines):
        rolls, malformed = [], 0
        for line in lines:
            if "[NetworkMatch] Dice RollId=" not in line:
                continue
            event = marker.search(line)
            if not event:
                malformed += 1
            else:
                rolls.append(event.groups())
        counts = Counter(key for key, _ in rolls)
        return rolls, {"observations": len(rolls), "unique": len(counts),
                       "duplicates": sorted(k for k, n in counts.items() if n > 1),
                       "malformed": malformed}

    host, h = collect(host_lines)
    client, c = collect(client_lines)
    left, right = dict(host), dict(client)
    return {
        "host": h, "client": c,
        "ordered_agreement": bool(host) and host == client and not h["duplicates"]
        and not h["malformed"] and not c["malformed"],
        "host_only": sorted(left.keys() - right.keys()),
        "client_only": sorted(right.keys() - left.keys()),
        "different_faces": sorted(k for k in left.keys() & right.keys() if left[k] != right[k]),
    }


def summarize(lines):
    starts, submitted, exhausted = {}, {}, set()
    decisions = {}
    retries = Counter()
    for line in lines:
        # Automation replays warnings (including rethrows) at test completion.
        if "LogSkaldDice:" not in line or "LogAutomationController:" in line:
            continue
        fields = dict(re.findall(r"(\w+)=([^\s]+)", line))
        if "[DiceDecision]" in line:
            if all(k in fields for k in ("Id", "Attempt", "Index", "Action", "Reason")):
                key = (fields["Id"], fields["Attempt"], fields["Index"], fields["Action"])
                decisions[key] = fields["Reason"]
            continue
        event = re.search(r"Dice roll ([0-9A-Fa-f-]+) (.*)", line)
        if not event:
            continue
        roll, message = event.groups()
        if message.startswith("started:"):
            starts[roll] = fields.get("physical")
        elif message.startswith("submitted:"):
            submitted[roll] = fields.get("allPhysical")
        elif message.startswith("exhausted physical recovery"):
            exhausted.add(roll)
        elif message.startswith("rethrowing"):
            retries[fields.get("timeout", "?")] += 1

    recovered = sorted(r for r, result in submitted.items()
                       if result == "0" and (starts.get(r) == "1" or r in exhausted))
    return {
        "submissions": len(submitted),
        "physical": sum(v == "1" for v in submitted.values()),
        "recoveries": len(recovered),
        "recovery_ids": recovered,
        "other_or_unknown": sum(v != "1" for v in submitted.values()) - len(recovered),
        "incomplete_ids": sorted((starts.keys() | exhausted) - submitted.keys()),
        "retry_events_by_timeout": dict(retries),
        "unresolved_die_events": dict(Counter(
            f"{key[3]}/{reason}" for key, reason in decisions.items())),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_log", type=Path)
    parser.add_argument("--client-log", type=Path)
    args = parser.parse_args()
    with args.host_log.open(encoding="utf-8-sig", errors="replace") as stream:
        report = summarize(stream)
        if args.client_log:
            stream.seek(0)
            with args.client_log.open(encoding="utf-8-sig", errors="replace") as client:
                report["network"] = compare_peers(stream, client)
    print(json.dumps(report, indent=2))
