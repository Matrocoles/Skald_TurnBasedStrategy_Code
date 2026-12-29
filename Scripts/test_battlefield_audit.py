import random
import re
import tempfile
import unittest
from pathlib import Path

if __package__:
    from . import battlefield_audit as audit
else:
    import battlefield_audit as audit


def flood(graph, start, excluded=None):
    found = {start}
    todo = [start]
    while todo:
        for node in graph[todo.pop()]:
            if node != excluded and node not in found:
                todo.append(node)
                found.add(node)
    return found


class BoardTests(unittest.TestCase):
    def test_stale_and_ambiguous(self):
        key = "AB" * 16
        line = "[SkaldBoard] " + key + "\n"
        self.assertEqual(audit.fresh_folder(line, Path("root"), set()), Path("root") / key)
        for log, old in (("", set()), (line, {key.lower()}), (line + line, set())):
            with self.assertRaises(ValueError):
                audit.fresh_folder(log, Path("root"), old)

    def test_private_routes(self):
        source = (audit.ROOT / "Source/Skald/Skald_TurnManager.cpp").read_text(encoding="utf-8-sig")
        self.assertIn("/Game/Arena/Maps/Demonstration", audit.BOARDS)
        for original, recipe in audit.layouts().items():
            self.assertIn(original, audit.BOARDS)
            self.assertRegex(recipe["sha256"], r"^[a-f0-9]{64}$")
            self.assertIn(f'TEXT("{original}"), TEXT("{recipe["suffix"]}")', source)
            for change in recipe["actors"].values():
                for pose in ("before", "after"):
                    self.assertEqual([len(row) for row in change[pose]], [3, 3, 3])

    def test_against_removing_each_node(self):
        rng = random.Random(322)
        for _ in range(200):
            graph = {i:set() for i in range(rng.randrange(2,35))}
            for v in graph:
                for w in range(v):
                    if rng.random() < .115:
                        graph[v].add(w)
                        graph[w].add(v)
            expected = {}
            for node in graph:
                rest = flood(graph,node)-{node}
                largest = max((len(flood(graph,v,node)) for v in graph[node]),default=0)
                if len(rest)>largest:
                    expected[node] = len(rest)-largest
            self.assertEqual(audit.cuts(graph),expected)

    def test_deep_chain(self):
        links = {i:{v for v in [i-1,i+1] if 0<=v<2304} for i in range(2304)}
        self.assertEqual(audit.cuts(links)[1152],1151)

    def test_bad_link(self):
        for bad in (16, 32, 512, -1):
            with self.assertRaises(ValueError):
                audit.graph_for({(0,0):dict(links=bad,block="clear",region=0)})

    def test_board(self):
        names = '|'.join(f'{f}-{i:02}' for f in ('IRN','KIN','OME','RUN') for i in range(1,12))
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root/'Board.txt').write_text('/Game/Test\n3 2 44 1\n')
            surface = 'x,y,world_x,world_y,z,static,scenery,opaque,rough,host_frame\n'
            group = 'x,y,height,rough,block,region,spanning,preferred,links,profiles\n'
            traces = 'x,y,actor,mesh\n'
            for y in range(2):
                for x in range(3):
                    surface += f'{x},{y},{x},{y},0,{y},0,0,0,0\n'
                    traces += f'{x},{y},Ground,Plane\n'
                    values = 'static,-1,0,0,0' if y else f'clear,0,1,1,{[32,40,8][x]}'
                    group += f'{x},{y},0,0,{values},{names}\n'
            (root/'CanonicalSurface.csv').write_text(surface)
            (root/'Surfaces.csv').write_text(traces)
            (root/'Group-0.csv').write_text(group)
            with self.assertRaises(ValueError):
                audit.describe(root,'/Game/Wrong')
            row = audit.describe(root,'/Game/Test')
            audit.atlas([row], root)
            page = (root/'atlas.html').read_text(encoding='utf-8')
            self.assertEqual(page.count('<rect '),6)
            self.assertEqual(page.count('<circle '),1)
            self.assertEqual(row['status'],'REVIEW')
            self.assertEqual(row['groups'][0]['cuts'][0]['x'],1)
            (root/'Group-0.csv').write_text(group.replace('clear,0,1,1,','clear,0,1,0,'))
            self.assertEqual(audit.describe(root)['status'],'BLOCKED')

    def test_configured(self):
        ini = (audit.ROOT/'Config/DefaultGame.ini').read_text(encoding="utf-8-sig")
        packages = set(re.findall(r'MapsToCook=[(]FilePath="([^"]+)"',ini))
        self.assertTrue(set(audit.BOARDS)-{audit.FOUNDATION} <= packages)
        self.assertIn(audit.MASTER,packages)
