"""Review static navigation for all printed profiles. Never saves a level."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import uuid

if __package__:
    from .compare_battlefields import survey, cells
else:
    from compare_battlefields import survey, cells

ROOT = Path(__file__).resolve().parents[1]
PREFIX = "/Game/Blueprints/Maps/"
MASTER = PREFIX + "ForestMaps/Skald_BM_Forest_Camp_01"
FOUNDATION = MASTER + "_Foundation"
BOARDS = [FOUNDATION] + [PREFIX + x for x in (
    "Ruins/Ruins_01", "Skald_BM_Tundra_01", "TundraMaps/Skald_Tundra_BM_02",
    "Skald_BM_Desert_01", "DesertMaps/DesertMap_02", "Skald_BM_Island_01")]
BOARDS.append("/Game/Arena/Maps/Demonstration")


def layouts():
    return json.loads((ROOT / "Scripts/battlefield_layouts.json").read_text(encoding="utf-8"))


def selected_boards():
    """Require all private packages for certification. Never fall back to a master."""
    plans = layouts()
    boards = []
    for board in BOARDS:
        if board in plans:
            master = ROOT / ("Content" + board[5:] + ".umap")
            if hashlib.sha256(master.read_bytes()).hexdigest() != plans[board]["sha256"]:
                raise ValueError("Source revision changed: " + board)
            board += plans[board]["suffix"]
        path = ROOT / ("Content" + board[5:] + ".umap")
        if not path.is_file() or path.stat().st_size < 1024:
            raise ValueError("Missing map or LFS pointer: " + board)
        boards.append(board)
    return boards


def cuts(graph):
    """Iterative low-link search. Rank each cut by anchors outside its largest remaining piece."""
    seen, low, size, result = {}, {}, {}, {}
    for root in graph:
        if root in seen:
            continue
        parent, pieces = {root: None}, {}
        stack = []

        def enter(node):
            seen[node] = low[node] = len(seen)
            size[node] = 1
            pieces[node] = []
            stack.append((node, iter(graph[node])))

        enter(root)
        while stack:
            v, neighbours = stack[-1]
            w = next(neighbours, None)
            if w is None:
                stack.pop()
                p = parent[v]
                if p is not None:
                    size[p] += size[v]
                    low[p] = min(low[p], low[v])
                    if low[v] >= seen[p]:
                        pieces[p].append(size[v])
            elif w not in seen:
                parent[w] = v
                enter(w)
            elif w != parent[v]:
                low[v] = min(low[v], seen[w])
        for v, branches in pieces.items():
            other = size[root]-1-sum(branches)
            if other:
                branches.append(other)
            if len(branches) > 1:
                result[v] = size[root]-1-max(branches)
    return result


def graph_for(rows):
    graph = {}
    for (x, y), row in rows.items():
        p = x, y
        mask = int(row["links"])
        clear = row["block"] == "clear"
        if mask & ~495 or (not clear and mask) or clear != (int(row["region"]) >= 0):
            raise ValueError(f"invalid link mask or region at {p}")
        if clear:
            graph[p] = {(x+i%3-1, y+i//3-1) for i in range(9) if mask & (1 << i)}
    unseen = set(graph)
    regions = set()
    for start in graph:
        if start not in unseen:
            continue
        region = rows[start]["region"]
        if region in regions:
            raise ValueError(f"disconnected region at {start}")
        regions.add(region)
        unseen.remove(start)
        queue = [start]
        for p in queue:
            for q in graph[p]:
                if p not in graph.get(q, ()) or rows[q]["region"] != region:
                    raise ValueError(f"invalid reciprocal step {p} to {q}")
                if q in unseen:
                    unseen.remove(q)
                    queue.append(q)
    return graph, len(regions)


def describe(folder, expected=None):
    board, shape = (folder / 'Board.txt').read_text(encoding="utf-8-sig").splitlines()
    if expected and board != expected:
        raise ValueError(f"requested {expected}, loaded {board}")
    width, height, total, count = map(int, shape.split())
    surface, profiles = survey(folder, False)
    catalog = (ROOT / "Source/Skald/PrintedWeapons.inl").read_text(encoding="utf-8-sig")
    ids = set(re.findall(r'^\{"([A-Z]+-\d+)"', catalog, re.M))
    if total != 44 or len(ids) != 44 or profiles.keys() != ids:
        raise ValueError("expected all 44 distinct printed profiles")
    if width < 2 or height < 2 or len(surface) != width*height or (width-1,height-1) not in surface:
        raise ValueError("incomplete board dimensions")
    traces = cells(folder / "Surfaces.csv")
    if traces.keys() != surface.keys():
        raise ValueError("incomplete surface traces")
    groups = {}
    for name, rows in profiles.items():
        groups.setdefault(id(rows), []).append(name)
    if len(groups) != count:
        raise ValueError("unexpected group count")
    results = []
    common = set(surface)
    for members in groups.values():
        rows = profiles[members[0]]
        graph, regions = graph_for(rows)
        preferred = {p for p in graph if rows[p]["preferred"] == "1"}
        common.intersection_update(preferred)
        balance = min(sum(x < width//2 for x, y in preferred),
                      sum(x >= width-width//2 for x, y in preferred))
        bottlenecks = cuts(graph)
        def location(point):
            return dict(x=point[0], y=point[1], actor=traces[point]["actor"],
                        mesh=traces[point]["mesh"], z=surface[point]["z"])
        islands = {}
        for p in sorted(graph.keys()-preferred):
            islands.setdefault(rows[p]["region"], []).append(p)
        results.append(dict(profiles=sorted(members), regions=regions, stands=len(graph),
            smaller_half=balance, outside=len(graph)-len(preferred),
            islands=[dict(location(points[0]), stands=len(points)) for points in islands.values()],
            cuts=[dict(location(p), separated=bottlenecks[p])
                  for p in sorted(bottlenecks, key=lambda p: (-bottlenecks[p], p))]))
    return dict(board=board, survey=str(folder), width=width, height=height, groups=results,
                common=len(common), status="BLOCKED" if not common or any(not g["smaller_half"] for g in results)
                else "REVIEW" if any(g["outside"] or g["cuts"] for g in results) else "CONNECTED")


def fresh_folder(log, root, previous):
    tokens = re.findall(r'\[SkaldBoard\] ([0-9A-Fa-f]{32})\b', log)
    if len(tokens) != 1 or tokens[0].lower() in previous:
        raise ValueError("expected one fresh survey from the launched process")
    return root / tokens[0]


def launch(editor, board, output, timeout, crowd=False):
    # Run one isolated, non-saving editor game per board. Only accept this process's survey.
    logfile = output / (uuid.uuid4().hex + ".log")
    args = [str(editor.resolve()), str(ROOT/"Skald.uproject"), board, "-game", "-unattended",
            "-NoSound", "-NullRHI", "-NoSplash", "-SkaldMarchTerrain", "-SkaldFourArmies",
            "-SkaldFourArmiesOptimized", "-SkaldArtOfWar", "-SkaldChampions",
            "-abslog="+str(logfile), "-ExecCmds=Skald.ValidateBattlefield,Quit"]
    if crowd:
        args[-1:] = ["-SkaldCrowdProbe", "-ExecCmds=skald.VerifyMarch 1,skald.ApproachFilter 2,"
                     "Skald.ValidateBattlefield,Skald.ProbeCrowd,Quit"]
    root = ROOT/"Saved/Diagnostics/Battlefields"
    previous = {p.name.lower() for p in root.glob('*')}
    subprocess.run(args, cwd=ROOT, check=True, timeout=timeout)
    log = logfile.read_text(encoding="utf-8-sig", errors="replace")
    result = describe(fresh_folder(log, root, previous), board)
    if crowd:
        matches = re.findall(r'\[CrowdProbe\] Units=16 Contact=(\d+) Routes=(\d+) Waiting=(\d+) AI=(\d)/(\d)', log)
        if len(matches) != 1 or "MarchMismatch" in log or "ApproachMismatch" in log:
            raise ValueError(f"incomplete or inconsistent crowded run, inspect {logfile}")
        result["crowd"] = dict(zip(("contact","routes","waiting","attacker_ai","defender_ai"),map(int,matches[0])))
    return result


def atlas(results, output):
    """Local, stand-alone review page. Reopen the CSVs to keep JSON compact."""
    from html import escape
    with (output/"atlas.html").open("w", encoding="utf-8") as page:
        page.write("""<!doctype html><meta charset="utf-8"><title>Skald | Battlefield review</title>
<style>body{background:#161817;color:#efe9d7;font:17px system-ui;max-width:1080px;margin:4vh auto;padding:1rem}
h1,h2{font-family:Georgia;color:#ebc67c}summary{cursor:pointer;padding:12px;background:#272c29;margin:4px 0}
svg{width:100%;max-height:74vh}rect:hover{stroke:white;stroke-width:.12}p{line-height:1.55}</style>
<h1>SKALD &nbsp; / &nbsp; Battlefield review</h1>
<p>Open a profile group and hover over an anchor to inspect its surface. X increases to the right and Y down.
Gold dots mark single anchors whose removal splits a region. The number separated counts anchors outside
the largest remaining piece. Red marks stands outside the preferred region. Green marks preferred stands,
brown marks rough preferred ground and grey marks blocked positions. This survey excludes live fighters.</p>""")
        for item in results:
            page.write(f'<h2>{escape(item["board"])} · {item["status"]}</h2>')
            if "error" in item:
                page.write(f'<p>{escape(item["error"])}</p>')
                continue
            folder = Path(item["survey"])
            _, profiles = survey(folder, False)
            traces = cells(folder/"Surfaces.csv")
            for group in item["groups"]:
                rows = profiles[group["profiles"][0]]
                marks = {(p["x"], p["y"]):p["separated"] for p in group["cuts"]}
                page.write(f'<details><summary>{", ".join(group["profiles"])} · {group["regions"]} regions · '
                           f'{len(marks)} cuts · {group["outside"]} outside</summary>'
                           f'<svg viewBox="0 0 {item["width"]} {item["height"]}">')
                for (x,y), cell in rows.items():
                    trace = traces[x,y]
                    colour = ("#464948" if cell["block"] != "clear" else "#ba4e44" if cell["preferred"] != "1"
                              else "#926d45" if cell["rough"] == "1" else "#327468")
                    n = marks.get((x,y),0)
                    label = (f'({x},{y}) Z {cell["height"]} | {cell["block"]} | region {cell["region"]} | '
                             f'{trace["actor"]} {trace["mesh"]} | separated {n}')
                    page.write(f'<rect x="{x}" y="{y}" width=".96" height=".96" fill="{colour}">'
                               f'<title>{escape(label)}</title></rect>')
                    if n:
                        page.write(f'<circle cx="{x+.48}" cy="{y+.48}" r=".32" fill="#ffd04c" pointer-events="none"/>')
                page.write('</svg></details>')


def report(results, output):
    atlas(results, output)
    (output/"boards.json").write_text(json.dumps(results, indent=2), encoding="utf-8")
    with (output/"review.csv").open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerow("board profiles kind x y z actor mesh anchors".split())
        for item in results:
            for group in item.get("groups", []):
                for key in ("cuts", "islands"):
                    for p in group[key]:
                        writer.writerow([item["board"], "|".join(group["profiles"]), key,
                                         p["x"],p["y"],p["z"],p["actor"],p["mesh"],
                                         p.get("separated",p.get("stands"))])
    for item in results:
        print(item["status"], item["board"], item.get("error",""))
    print(output)
    return 2 if any(i["status"]=="ERROR" for i in results) else int(any(
        i["status"]=="BLOCKED" for i in results))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--editor", type=Path, help="UE 5.5.4 UnrealEditor executable")
    source.add_argument("--cook-list", action="store_true", help="Emit the configured maps plus verified local variants for UAT")
    parser.add_argument("--layouts", action="store_true", help="Survey the reviewed private variants")
    parser.add_argument("--crowd", action="store_true", help="Exercise a disposable 16-fighter formation after the static survey")
    source.add_argument("--surveys", nargs="+", type=Path, help="new host survey directories")
    parser.add_argument("--maps", nargs="+", help="specific /Game/ packages, default eight boards")
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    if (args.layouts and args.maps) or ((args.layouts or args.crowd) and not args.editor):
        parser.error("--layouts and --crowd require --editor. Choose either --layouts or --maps.")
    if args.cook_list:
        ini = (ROOT/"Config/DefaultGame.ini").read_text(encoding="utf-8-sig")
        base = re.findall(r'^\+MapsToCook=\(FilePath="([^"]+)"', ini, re.M)
        if args.maps or not base:
            parser.error("expected project MapsToCook and no --maps override")
        print("+".join(dict.fromkeys(base + selected_boards())))
        return 0
    boards = selected_boards() if args.layouts else args.maps or BOARDS
    if args.maps and not args.editor or any(not re.fullmatch(r"/Game/[A-Za-z0-9_/]+", b) for b in boards):
        parser.error("--maps requires --editor and valid /Game/ package names")
    if args.timeout <= 0:
        parser.error("expected a positive process timeout")
    output = ROOT/"Saved/Diagnostics/U0322"/uuid.uuid4().hex
    output.mkdir(parents=True)
    results = []
    for key in args.surveys or boards:
        try:
            results.append(describe(key) if args.surveys else launch(args.editor,key,output,args.timeout,args.crowd))
        except (OSError, ValueError, KeyError, csv.Error, subprocess.SubprocessError) as exc:
            results.append(dict(status="ERROR", board=str(key), error=str(exc)))
    return report(results, output)


if __name__ == "__main__":
    sys.exit(main())
