"""Summarize a single host log. Keep network events separate from manager rolls."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def summarize(lines):
    starts, submitted, exhausted = {}, {}, set()
    decisions = {}
    retries = Counter()
    for line in lines:
        if "LogSkaldDice:" not in line:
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
    args = parser.parse_args()
    with args.host_log.open(encoding="utf-8-sig", errors="replace") as stream:
        print(json.dumps(summarize(stream), indent=2))
