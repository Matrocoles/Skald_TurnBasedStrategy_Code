import tempfile
import unittest
from pathlib import Path

if __package__:
    from .compare_battlefields import compare
else:
    from compare_battlefields import compare


class PeerSurvey(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.host, self.guest = [Path(tmp.name) / k for k in ("host", "guest")]
        for idx, folder in enumerate((self.host, self.guest)):
            folder.mkdir()
            (folder / "CanonicalSurface.csv").write_text(
                "x,y,world_x,world_y,z,static,scenery,opaque,rough,host_frame\n"
                f"0,0,0,0,125.09,0,0,0,0,{idx}\n")
            names = "|".join(f"{f}-{n:02}" for f in ("IRN","KIN","OME","RUN") for n in range(1,12))
            (folder / f"Group-{idx}.csv").write_text(
                "x,y,height,rough,block,region,spanning,preferred,profiles\n"
                f"0,0,125.09,0,clear,0,1,1,{names}\n")

    def test_agreement(self):
        compare(self.host, self.guest)

    def test_bad_inputs(self):
        for name, before, after in (("CanonicalSurface", "125.09", "124.09"),
                                    ("CanonicalSurface", ",1\n", ",0\n"),
                                    ("Group-1", "clear,0", "clear,2"),
                                    ("Group-1", "IRN-01|", ""),
                                    ("Group-1", "IRN-01", "IRN-02")):
            with self.subTest(change=(name, before, after)):
                path = self.guest / (name+".csv")
                original = path.read_text()
                path.write_text(original.replace(before, after))
                with self.assertRaises(ValueError):
                    compare(self.host, self.guest)
                path.write_text(original)


if __name__ == "__main__":
    unittest.main()
