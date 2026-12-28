"""Compare paired editor surveys from Skald.ValidateBattlefield with -SkaldMarchTerrain."""
import argparse
import csv
import math
from pathlib import Path
import re


def cells(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = {}
        for row in csv.DictReader(stream):
            point = int(row.pop("x")), int(row.pop("y"))
            if point in rows or min(point) < 0 or None in row or None in row.values():
                raise ValueError(f"{path}: invalid cell {point}")
            rows[point] = row
    if not rows or len(rows) != (max(x for x, y in rows)+1)*(max(y for x, y in rows)+1):
        raise ValueError(f"{path}: incomplete rectangle")
    return rows


def survey(folder, guest):
    surface = cells(folder / "CanonicalSurface.csv")
    for point, row in surface.items():
        if row.pop("host_frame") != str(int(guest)):
            raise ValueError(f"{folder}: wrong peer or missing authoritative frame at {point}")
        if not all(math.isfinite(float(row[k])) for k in ("world_x", "world_y", "z")) or any(
                row[k] not in ("0", "1") for k in ("static", "scenery", "opaque", "rough")):
            raise ValueError(f"{folder}: invalid surface at {point}")
    groups = {}
    for path in folder.glob("Group-*.csv"):
        data = cells(path)
        if data.keys() != surface.keys():
            raise ValueError(f"{path}: inconsistent dimensions")
        profiles = None
        for point, row in data.items():
            members = sorted(row.pop("profiles").split("|"))
            if profiles is None:
                profiles = members
            if members != profiles or not math.isfinite(float(row["height"])) or not row["block"]:
                raise ValueError(f"{path}: invalid profile row at {point}")
            for field in ("rough", "region", "spanning", "preferred"):
                int(row[field])
        for profile in profiles:
            if profile in groups:
                raise ValueError(f"{path}: duplicate {profile}")
            groups[profile] = data
    return surface, groups


def compare(host, guest):
    catalog = Path(__file__).resolve().parents[1] / "Source/Skald/PrintedWeapons.inl"
    expected = set(re.findall(r'^\{"([A-Z]+-\d+)"', catalog.read_text(encoding="utf-8-sig"), re.M))
    a, left = survey(host, False)
    b, right = survey(guest, True)
    if len(expected) != 44 or left.keys() != expected or right.keys() != expected:
        raise ValueError(f"catalog mismatch: host {expected ^ left.keys()}, guest {expected ^ right.keys()}")
    if a.keys() != b.keys():
        raise ValueError("peer dimensions differ")
    errors = []
    for label in ["surface", *sorted(expected)]:
        one, two = (a, b) if label == "surface" else (left[label], right[label])
        differences = [p for p in one if one[p] != two[p]]
        if differences:
            p = differences[0]
            errors.append(f"{label}: {len(differences)} differences, first {p}: {one[p]} vs {two[p]}")
    if errors:
        raise ValueError("\n".join(errors))
    print(f"Peer agreement: {len(a)} cells, {len(expected)} profiles. Reachability requires separate validation.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", type=Path)
    parser.add_argument("guest", type=Path)
    args = parser.parse_args()
    try:
        compare(args.host, args.guest)
    except (OSError, ValueError, KeyError, csv.Error) as exc:
        parser.error(str(exc))
