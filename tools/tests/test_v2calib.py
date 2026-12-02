"""tools/v2calib.py: every generated calibration theme loads through the strict loader (sim/v2_areas) and its start
screen holds exactly one block of the named type."""
import importlib.util
import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("v2calib", ROOT / "tools" / "v2calib.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

TYPES = "text value picture button group count badge channel radar spectrum list para map chart touchpad".split()


def areas(folder):
    r = subprocess.run([str(ROOT / "sim" / "v2_areas"), str(folder)], capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


def block_types(out):
    return re.findall(r"^type (\w+) area (\d+)$", out, re.M)


class CalibThemes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["make", "-C", str(ROOT / "sim"), "v2_areas"], check=True, capture_output=True)
        cls.tmp = tempfile.TemporaryDirectory()
        cls.out = Path(cls.tmp.name)
        mod.generate(cls.out)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_every_type_has_a_folder(self):
        names = sorted(p.name for p in self.out.iterdir())
        self.assertEqual(names, sorted(["cal-" + t for t in TYPES] + ["cal-empty", "cal-value-x2", "standin"]))

    def test_each_loads_and_holds_one_block_of_its_type(self):
        for t in TYPES:
            with self.subTest(t=t):
                rc, out, err = areas(self.out / ("cal-" + t))
                self.assertEqual(rc, 0, err)
                self.assertIn("bg 153600", out)
                self.assertEqual([x for x in block_types(out) if x[0] == t].__len__(), 1, out)

    def test_nothing_else_but_wrappers_beside_the_type(self):
        # a single block, or (for a type found only inside a group) the group around it
        for t in TYPES:
            with self.subTest(t=t):
                _, out, _ = areas(self.out / ("cal-" + t))
                others = [x[0] for x in block_types(out) if x[0] != t]
                self.assertTrue(set(others) <= {"group"}, out)

    def test_empty_has_no_blocks_on_scan(self):
        rc, out, err = areas(self.out / "cal-empty")
        self.assertEqual(rc, 0, err)
        self.assertEqual(block_types(out), [("group", str(44 * 44))])      # the loader refuses a screen with no blocks: a 44x44 invisible group
        self.assertIn("screen scan ", out)

    def test_hook_group_is_44x44(self):
        # the loader needs a 44x44 tap target to reach the other screens; every theme but cal-group carries one
        for t in TYPES:
            if t == "group":
                continue
            with self.subTest(t=t):
                _, out, _ = areas(self.out / ("cal-" + t))
                self.assertIn(("group", str(44 * 44)), block_types(out))

    def test_standin_adds_six_200x24_values_to_scan(self):
        rc, out, err = areas(self.out / "standin")
        self.assertEqual(rc, 0, err)
        # v2_areas reports a value's INK area (what the meter charges), not its 200x24 box: six value blocks, each inside the box
        vals = [int(a) for t, a in block_types(out) if t == "value"]
        self.assertGreaterEqual(len(vals), 6 + 9)   # Scan's own values plus the six added
        self.assertGreaterEqual(sum(1 for a in vals if 0 < a < 200 * 24), 6, vals)
        self.assertIn("screen scan ", out)

    def test_value_x2_is_a_scale_2_value_that_does_not_copy_the_standin(self):
        rc, out, err = areas(self.out / "cal-value-x2")
        self.assertEqual(rc, 0, err)
        self.assertIn("bg 153600", out)
        self.assertEqual(len([x for x in block_types(out) if x[0] == "value"]), 1, out)
        self.assertIn(("group", str(44 * 44)), block_types(out))
        m = json.loads((self.out / "cal-value-x2" / "theme.json").read_text())
        self.assertEqual(m["start"], "scan")
        blocks = json.loads((self.out / "cal-value-x2" / "screens" / "scan.json").read_text())["blocks"]
        v = [b for b in blocks if b["type"] == "value"]
        self.assertEqual(len(v), 1)
        self.assertEqual(v[0]["scale"], 2)
        self.assertNotIn(v[0]["source"], mod.STANDIN_SOURCES)
        stand = json.loads((self.out / "standin" / "screens" / "scan.json").read_text())["blocks"]
        self.assertNotIn(v[0]["rect"], [b["rect"] for b in stand if b.get("type") == "value"])
        self.assertEqual(v[0]["rect"][2:], [120, 24])
        x, w = v[0]["rect"][0], v[0]["rect"][2]
        self.assertTrue(x + w <= 190 or x >= 390)      # away from the stand-in's x 190..390

    def test_start_screen_is_an_engine_screen(self):
        for d in sorted(self.out.iterdir()):
            with self.subTest(d=d.name):
                _, out, _ = areas(d)
                self.assertRegex(out, r"(?m)^screen \w+ engine \w+ s \d+$")

    def test_probe_expected_screen_agrees_with_the_loader(self):
        # the probe reads ui/router.h; v2_areas prints the engine index: they must name the same screen number
        ps = importlib.util.spec_from_file_location("mp2", ROOT / "tools" / "meterprobe_v2.py")
        mp = importlib.util.module_from_spec(ps)
        ps.loader.exec_module(mp)
        for d in sorted(self.out.iterdir()):
            with self.subTest(d=d.name):
                n = int(re.search(r" s (\d+)$", areas(d)[1], re.M).group(1))
                self.assertEqual(mp.expected_screen(d), n)

    def test_picture_has_its_art_file_and_is_listed(self):
        m = json.loads((self.out / "cal-picture" / "theme.json").read_text())
        self.assertTrue(m["art"])
        for f in m["art"]:
            self.assertTrue((self.out / "cal-picture" / "art" / f).is_file())

    def test_a_refused_theme_exits_2(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "theme.json").write_text("{}")
            self.assertEqual(areas(d)[0], 2)


if __name__ == "__main__":
    unittest.main()
