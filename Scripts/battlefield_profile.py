"""Summarize -SkaldRuntimeProfile campaigns. No inference about missing samples."""
import argparse
import collections
import csv
import json
import math
from pathlib import Path
import re


def stats(values):
    values = sorted(v for v in values if math.isfinite(v))
    if not values:
        return None
    return dict(n=len(values), median=values[(len(values)-1)//2],
                p95=values[math.ceil(.95*len(values))-1], peak=values[-1])


def samples(log, frames):
    windows = {}
    grouped = collections.defaultdict(lambda: collections.defaultdict(list))
    for line in log.splitlines():
        if "[RuntimeProfile] Window=" not in line:
            continue
        row = dict(re.findall(r"(\w+)=(\S+)", line))
        key = row["Stage"] + "/" + row["Map"] + "/" + row["Site"]
        windows[row["Window"]] = key
        for field in ("Local", "Budget", "Pool", "Over"):
            if int(row[field]) >= 0:
                grouped[key][field].append(round(int(row[field])/1048576, 2))
        used, budget = int(row["Local"]), int(row["Budget"])
        if used >= 0 and budget > 0:
            grouped[key]["above_budget"].append(int(used > budget))
    missing = 0
    for row in csv.DictReader(frames):
        key = windows.get(row["window"])
        if key is None:
            missing += 1
            continue
        for name in ("interval_ms", "game_ms", "render_ms", "gpu_ms"):
            if float(row[name]) > 0:
                grouped[key][name].append(float(row[name]))
    return {"unmatched_frames": missing, "stages": {
        k: {field: (sum(v) if field == "above_budget" else stats(v)) for field, v in g.items()}
        for k, g in grouped.items()}}


def attacks(host, client):
    # Local controller request numbers restart per peer. Use the replicated
    # activation GUID as well. Do not match host and guest by actor names.
    events = collections.defaultdict(list)
    for role, log in (("host", host), ("client", client)):
        for event, detail in re.findall(r"\[AttackRequest\] (Send|Authority|Ack) ([^\r\n]+)", log):
            row = dict(re.findall(r"(\w+)=(\S+)", detail))
            events[role, event].append(row)
    def key(row):
        return row["Stamp"], row["Id"], row["Slot"], row["Target"]

    authority = collections.Counter(map(key, events["host", "Authority"]))
    decisions = {key(r): (r["Status"], r.get("AP")) for r in events["host", "Authority"]}
    requests = collections.Counter((r["Stamp"], r["Id"], r["Slot"], r["Target"])
                                   for role in ("host", "client") for r in events[role, "Send"])
    result = {"receipts": collections.Counter(r["Status"] for r in events["host", "Authority"]),
              "missing_authority": sum((requests-authority).values()),
              "unexpected_authority": sum((authority-requests).values())}
    for role in ("host", "client"):
        sends = collections.Counter(r["Id"] for r in events[role, "Send"])
        acks = collections.Counter(r["Id"] for r in events[role, "Ack"] if r["Status"] != "Ready")
        # A receipt with the right sequence can still report the wrong
        # status or post-command budget. Only compare unambiguous requests.
        responses = {r["Id"]: (r["Status"], r.get("AP")) for r in events[role, "Ack"]
                     if r["Status"] != "Ready"}
        compared = mismatched = 0
        for row in events[role, "Send"]:
            seq, identity = row["Id"], key(row)
            if sends[seq] == acks[seq] == requests[identity] == authority[identity] == 1:
                compared += 1
                mismatched += responses[seq] != decisions[identity]
        result[role] = dict(sent=sum(sends.values()), missing=sum((sends-acks).values()),
                            extra=sum((acks-sends).values()), compared=compared, mismatched=mismatched)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    root = parser.parse_args().directory
    logs = {peer: (root / f"{peer}.log").read_text(errors="replace") for peer in ("Host", "Client")}
    report = {"attacks": attacks(logs["Host"], logs["Client"])}
    for peer, log in logs.items():
        with (root / f"{peer}Profile/Frames.csv").open(encoding="utf-8-sig") as stream:
            report[peer] = samples(log, stream)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
