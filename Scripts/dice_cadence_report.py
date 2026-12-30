"""Describe Skald.Dice.PhysicalCadence logs without pooling repeated launches."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def report(text):
    throws = {}
    seen = set()
    groups = {}
    seeds = set()
    single = Counter()
    for line in text.splitlines():
        if "LogAutomationController:" in line:
            continue
        if "[DiceFairness] Id=" in line:
            values = dict(re.findall(r"(\w+)=(\S+)", line))
            if values["Id"] in seen:
                raise ValueError("Duplicate dice submission")
            seen.add(values["Id"])
            throws[values["Id"]] = values
        elif "[DiceCadence] Id=" in line:
            sample = dict(re.findall(r"(\w+)=(\S+)", line))
            roll = throws.pop(sample["Id"])
            seeds.add(sample["Seed"])
            group = groups.setdefault(sample["Hz"], dict(throws=0, physical=0, retries=0, faces=Counter()))
            group["throws"] += 1
            group["retries"] += int(roll["Retries"])
            if roll["Mode"] == "Physical":
                faces = [int(v) for v in roll["Faces"].split(",")]
                if (len(faces) != int(sample["N"]) or len(faces) != int(sample["Poses"]) or
                        not all(1 <= face <= 6 for face in faces)):
                    raise ValueError("Invalid physical sample")
                group["physical"] += 1
                group["faces"].update(faces)
                if len(faces) == 1:
                    single.update(faces)
    if throws or not groups:
        raise ValueError("Incomplete cadence sample")
    result = {"frequencies": groups, "distinct_launch_seeds": len(seeds)}
    # Multi-body collisions can correlate faces. Use only a single die per
    # independent launch and never discard RNG recoveries from this screen.
    if (len(seeds) == sum(g["throws"] for g in groups.values()) and
            all(g["physical"] == g["throws"] for g in groups.values()) and single.total() >= 30):
        expected = single.total() / 6
        result["single_die_screen"] = dict(n=single.total(), counts=single, df=5,
            chi_squared=sum((single[i]-expected)**2/expected for i in range(1, 7)))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    print(json.dumps(report(parser.parse_args().log.read_text(errors="replace")), indent=2))
