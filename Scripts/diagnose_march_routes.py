"""Read-only cross-check of failed reverse floods against a static battlefield survey."""
import argparse
import csv
import json
from collections import Counter, defaultdict, deque
from pathlib import Path


def read_tape(path):
    with path.open() as file:
        version, *fields = file.readline().split()
        width, count, origin, budget, choice, before, after, n = map(int, fields)
        cells = [int(c, 16) for c in file.readline().strip()]
        edges = [tuple(map(int, line.split())) for line in file if line.strip()]
    if (version not in ("SKALD1", "SKALD2") or width < 1 or count % width or len(cells) != count
            or len(edges) != n or not 0 <= origin < count or budget <= 0
            or any(len(e) != 3 or not 0 <= e[0] < count or not -1 <= e[1] < count
                   or e[2] < 0 for e in edges)):
        raise ValueError(f"Malformed route {path}")
    if choice != -1 or before != -1 or after != -1 or any(b == -1 for _, b, _ in edges):
        raise ValueError(f"Expected a failed reverse flood only in {path}")
    return width, origin, budget, cells, edges


def diagnose(path, grid):
    width, origin, budget, cells, edges = read_tape(path)
    def xy(i):
        return i % width, i // width
    if len(grid) != len(cells) or any(xy(i) not in grid for i in range(len(cells))):
        raise ValueError("Survey and route extents disagree")
    goals = {i for i, flags in enumerate(cells) if flags & 6 == 6}
    incoming = defaultdict(list)
    for a, b, cost in edges:
        if 0 < cost <= budget:
            incoming[b].append(a)
    reached = set(goals)
    queue = deque(goals)
    while queue:
        for i in incoming[queue.popleft()]:
            if i not in reached:
                reached.add(i)
                queue.append(i)
    if origin in reached:
        raise ValueError("Tape contradicts recorded unreachable origin")
    cut = [(a, b, cost) for a, b, cost in edges if b in reached and a not in reached]
    def labels(nodes):
        return dict(sorted(Counter(int(grid[xy(i)]["region"]) for i in nodes).items()))
    def delta(edge):
        return abs(float(grid[xy(edge[0])]["height"]) - float(grid[xy(edge[1])]["height"]))
    return dict(file=path.name, start=xy(origin), region=grid[xy(origin)]["region"], budget=budget,
                goals=sorted(map(xy, goals)), goal_regions=labels(goals), basin=len(reached),
                basin_regions=labels(reached), zero=sum(c == 0 for _, _, c in cut),
                over=sum(c > budget for _, _, c in cut),
                smallest_cut_dz=round(min(map(delta, cut)), 2) if cut else None,
                cut=[(xy(a), xy(b), c, round(delta((a,b,c)),2)) for a,b,c in cut])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("survey", type=Path)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    with args.survey.open(encoding="utf-8-sig") as f:
        grid = {(int(row["x"]), int(row["y"])): row for row in csv.DictReader(f)}
    files = sorted(args.directory.glob("*-Approach-*.route"))
    if not files:
        parser.error("No captured routes")
    for path in files:
        print(json.dumps(diagnose(path, grid)))


if __name__ == "__main__":
    main()
