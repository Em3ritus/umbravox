import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("meterprobe_v2", Path(__file__).resolve().parents[1] / "meterprobe_v2.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

LOG = """[frm] d 153600 p 153600 us 98000 gap 0 a -1
[fv2] s 0 d 153600 c 42000
[eng] fr 410 sl 1640 compose 91000us
noise [fv2] s 0 d 1 c 1
[fv2] s 0 d 153600 c 43000
[fv2] s 0 d 16768 c 11611
[fv2] s 0 d 15"""


def frames(s, d, n=5, c=40000):
    return [{"screen": s, "drawn": d, "compose_us": c + i} for i in range(n)]


class ParseTests(unittest.TestCase):
    def test_only_complete_fv2_rows(self):
        self.assertEqual(mod.parse_fv2(LOG), [
            {"screen": 0, "drawn": 153600, "compose_us": 42000},
            {"screen": 0, "drawn": 153600, "compose_us": 43000},
            {"screen": 0, "drawn": 16768, "compose_us": 11611},
        ])

    def test_trailing_complete_line_counts(self):
        self.assertEqual(len(mod.parse_fv2("[fv2] s 3 d 4 c 5\n")), 1)

    def test_no_text(self):
        self.assertEqual(mod.parse_fv2(""), [])


class JudgeTests(unittest.TestCase):
    def test_good_run(self):
        ok, why = mod.judge(frames(3, 153600), expect_screen=3, redraw=True)
        self.assertTrue(ok, why)

    def test_wrong_screen_is_fallback(self):       # the board refused the theme and showed the built-in (scan = 0)
        ok, why = mod.judge(frames(0, 153600), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("fallback", why)

    def test_one_stray_screen_is_fallback(self):
        ok, why = mod.judge(frames(3, 153600) + frames(0, 153600, 1), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("fallback", why)

    def test_partial_frames_under_redraw_are_refused(self):
        ok, why = mod.judge(frames(3, 16768), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("V2REDRAW", why)

    def test_threshold_is_90_percent(self):
        self.assertTrue(mod.judge(frames(3, int(153600 * 0.9)), 3, True)[0])
        self.assertFalse(mod.judge(frames(3, int(153600 * 0.9) - 1), 3, True)[0])

    def test_one_stray_partial_frame_does_not_spoil_a_redraw_run(self):
        self.assertTrue(mod.judge(frames(3, 153600, 9) + frames(3, 16768, 1), 3, True)[0])

    def test_partial_frames_are_fine_without_redraw(self):
        self.assertTrue(mod.judge(frames(3, 16768), 3, False)[0])

    def test_no_frames(self):
        ok, why = mod.judge([], 3, True)
        self.assertFalse(ok)
        self.assertIn("no frames", why)


class CsvTests(unittest.TestCase):
    def test_rows(self):
        self.assertEqual(mod.csv_rows("cal-text", 2, frames(3, 153600, 1)), [["cal-text", 2, 3, 153600, 40000]])

    def test_only_accepted_runs_are_recorded(self):
        out, skipped = mod.record([], "cal-text", 1, frames(0, 153600), 3, True)
        self.assertEqual(out, [])
        self.assertEqual(len(skipped), 1)
        self.assertIn("cal-text", skipped[0])
        out, skipped = mod.record(out, "cal-text", 2, frames(3, 153600, 2), 3, True)
        self.assertEqual(len(out), 2)
        self.assertEqual(skipped, [])


class ExpectedScreenTests(unittest.TestCase):
    def test_router_enum(self):
        e = mod.router_screens()
        self.assertEqual((e["scan"], e["domain"], e["detail"], e["files"]), (0, 1, 9, 10))

    def test_theme_start_screen(self):
        root = Path(__file__).resolve().parents[2] / "ui" / "v2" / "builtin"
        self.assertEqual(mod.expected_screen(root), 0)


class ValidateTests(unittest.TestCase):
    def test_summary(self):
        s = mod.summarise({"builtin": [{"compose_us": 10000}] * 2, "example": [{"compose_us": 12000}], "standin": [{"compose_us": 11000}]})
        self.assertEqual(s["builtin"], (10000.0, 100.0))
        self.assertEqual(s["example"], (12000.0, 120.0))
        self.assertEqual(s["standin"], (11000.0, 110.0))


if __name__ == "__main__":
    unittest.main()
