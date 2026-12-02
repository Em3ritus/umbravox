import csv
import json
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EX = ROOT / "docs" / "v2" / "examples"
NAMES = ["train-%d" % i for i in range(1, 6)]


def rows():
    out = {}
    for n in NAMES:
        p = subprocess.run([str(ROOT / "sim" / "v2_features"), str(EX / n)], capture_output=True, text=True)
        out[n] = (p.returncode, p.stderr, list(csv.DictReader(p.stdout.splitlines())))
    return out


def sig(theme):
    d = json.loads((EX / theme / "screens" / "scan.json").read_text())
    return sorted((b.get("type"), tuple(b.get("rect", ()))) for b in d["blocks"] if "type" in b)


class TrainThemes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = rows()

    def test_all_load_on_scan(self):
        for n, (rc, err, r) in self.rows.items():
            self.assertEqual(rc, 0, "%s: %s" % (n, err))
            self.assertGreater(float(r[0]["frames"]), 0, n)

    def test_coverage(self):
        # list, chart, para and text cannot sit on the scan engine screen (the loader refuses them), and static text
        # never repaints in the Scan walk, so they are not required here.
        need = ["px1_value", "px2_value", "touch_radar", "px1_radar", "px1_spectrum", "px1_channel", "px1_badge",
                "px1_group", "px1_count"]
        for c in need:
            self.assertTrue(any(float(r[0][c]) > 0 for _, _, r in self.rows.values()), c)
        self.assertTrue(any(float(r[0]["touch_radar"]) == 0 for _, _, r in self.rows.values()), "a theme with no radar")

    def test_not_a_copy(self):
        demo = sig_demo()
        for n in NAMES:
            self.assertNotEqual(sig(n), demo, n)
        self.assertEqual(len({tuple(sig(n)) for n in NAMES}), 5)


def sig_demo():
    d = json.loads((EX / "blocks-demo" / "screens" / "scan.json").read_text())
    return sorted((b.get("type"), tuple(b.get("rect", ()))) for b in d["blocks"] if "type" in b)


if __name__ == "__main__":
    unittest.main()
