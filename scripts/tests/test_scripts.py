"""Unit tests for the CI helper scripts. Run: python3 -m unittest discover -s scripts/tests -v"""
import io
import json
import os
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from contextlib import redirect_stdout, redirect_stderr

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import coverage_report  # noqa: E402
import make_badges  # noqa: E402


def write(directory, name, text):
    path = os.path.join(directory, name)
    with open(path, "w") as fh:
        fh.write(text)
    return path


class ParseTestLog(unittest.TestCase):
    def test_reads_the_last_result_line(self):
        with tempfile.TemporaryDirectory() as d:
            p = write(d, "t.log", "[ PASS ] a\nRESULT: passed=1 failed=0 total=1\nnoise\nRESULT: passed=7 failed=2 total=9\n")
            self.assertEqual(make_badges.parse_test_log(p), (7, 2, 9))

    def test_missing_file_is_none(self):
        self.assertIsNone(make_badges.parse_test_log("/no/such/file"))
        self.assertIsNone(make_badges.parse_test_log(None))

    def test_log_without_summary_is_an_error(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(make_badges.parse_test_log(write(d, "t.log", "compiler exploded\n")), "error")

    def test_combine(self):
        self.assertEqual(make_badges.combine([(1, 0, 1), (2, 1, 3)]), (3, 1, 4))
        self.assertEqual(make_badges.combine([None, (2, 0, 2)]), (2, 0, 2))
        self.assertIsNone(make_badges.combine([None, None]))
        self.assertEqual(make_badges.combine([(1, 0, 1), "error"]), "error")


class Coverage(unittest.TestCase):
    def test_colour_bands(self):
        c = make_badges.coverage_color
        self.assertEqual(c(100), make_badges.GREEN)
        self.assertEqual(c(95), make_badges.GREEN)
        self.assertEqual(c(90), make_badges.LIME)
        self.assertEqual(c(80), make_badges.OLIVE)
        self.assertEqual(c(70), make_badges.YELLOW)
        self.assertEqual(c(50), make_badges.ORANGE)
        self.assertEqual(c(10), make_badges.RED)

    def test_read_coverage(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(make_badges.read_coverage(write(d, "c.json", json.dumps({"percent": 97.25}))), 97.25)
            self.assertIsNone(make_badges.read_coverage(write(d, "bad.json", "{not json")))
            self.assertIsNone(make_badges.read_coverage(write(d, "empty.json", "{}")))
            self.assertIsNone(make_badges.read_coverage(os.path.join(d, "missing.json")))


class Svg(unittest.TestCase):
    def test_badges_are_well_formed_xml_and_escape_text(self):
        svg = make_badges.badge_svg("a<b", 'x&"y', make_badges.GREEN)
        root = ET.fromstring(svg)
        self.assertTrue(root.tag.endswith("svg"))
        self.assertIn("a&lt;b", svg)

    def test_test_badge_states(self):
        tb = make_badges.tests_badge
        self.assertIn("12 passed", tb("tests", (12, 0, 12)))
        self.assertIn("2 failed", tb("tests", (10, 2, 12)))
        self.assertIn("unknown", tb("tests", None))
        self.assertIn("error", tb("tests", "error"))
        self.assertIn("no tests", tb("tests", (0, 0, 0)))

    def test_overall_badge_states(self):
        self.assertIn("passing", make_badges.overall_badge("success"))
        self.assertIn("failing", make_badges.overall_badge("failure"))
        self.assertIn("cancelled", make_badges.overall_badge("cancelled"))
        self.assertIn("unknown", make_badges.overall_badge("whatever"))

    def test_coverage_badge(self):
        self.assertIn("99.6%", make_badges.coverage_badge(99.6))
        self.assertIn("unknown", make_badges.coverage_badge(None))

    def test_main_writes_all_five_badges(self):
        with tempfile.TemporaryDirectory() as d:
            lin = write(d, "lin.log", "RESULT: passed=44 failed=0 total=44\n")
            cov = write(d, "cov.json", json.dumps({"percent": 99.6}))
            out = os.path.join(d, "badges")
            with redirect_stdout(io.StringIO()):
                rc = make_badges.main(["--out", out, "--linux-log", lin, "--coverage-json", cov, "--result", "success"])
            self.assertEqual(rc, 0)
            self.assertEqual(sorted(os.listdir(out)),
                             ["ci.svg", "coverage.svg", "tests-linux.svg", "tests-windows.svg", "tests.svg"])
            for name in os.listdir(out):
                ET.parse(os.path.join(out, name))  # every file parses
            with open(os.path.join(out, "tests-windows.svg")) as fh:
                self.assertIn("unknown", fh.read())  # no windows log given


class CoverageReport(unittest.TestCase):
    def test_summarize_and_format(self):
        merged = {"Source/Racket/A.cpp": {1: True, 2: True, 3: False, 4: True}, "Source/Racket/B.h": {1: True}}
        s = coverage_report.summarize(merged)
        self.assertEqual(s["lines"], 5)
        self.assertEqual(s["covered"], 4)
        self.assertEqual(s["percent"], 80.0)
        self.assertEqual(s["files"]["Source/Racket/A.cpp"]["missed_lines"], [3])
        self.assertIn("TOTAL", coverage_report.format_table(s))

    def test_summarize_empty(self):
        self.assertEqual(coverage_report.summarize({})["percent"], 0.0)

    def test_main_errors_when_no_data(self):
        with tempfile.TemporaryDirectory() as d, redirect_stderr(io.StringIO()):
            self.assertEqual(coverage_report.main(["--build-dir", d, "--source-root", d]), 2)

class LinuxScreensaverDaemon(unittest.TestCase):
    """Runs the real daemon script against a fake game and a fake idle-time source."""
    DAEMON = os.path.join(os.path.dirname(__file__), "..", "..", "screensaver", "linux", "racket-screensaver.sh")

    def run_daemon(self, idle_ms, timeout=300):
        import subprocess
        with tempfile.TemporaryDirectory() as d:
            log = os.path.join(d, "args.txt")
            game = write(d, "game.sh", '#!/bin/sh\necho "$@" >> "%s"\nsleep 3\n' % log)
            os.chmod(game, 0o755)
            env = dict(os.environ, RACKET_TEST_MODE="1", RACKET_IDLE_CMD="echo %d" % idle_ms)
            env.pop("XDG_SESSION_ID", None)
            subprocess.run(["bash", self.DAEMON, "--game", game, "--timeout", str(timeout),
                            "--poll", "1", "--max-loops", "1"], env=env, check=True, timeout=30)
            return open(log).read() if os.path.exists(log) else None

    def test_starts_the_game_fullscreen_in_screensaver_mode_when_idle(self):
        args = self.run_daemon(idle_ms=400000)
        self.assertIsNotNone(args)
        self.assertIn("-screensaver", args)
        self.assertIn("-fullscreen", args)

    def test_does_nothing_while_the_user_is_active(self):
        self.assertIsNone(self.run_daemon(idle_ms=1000))

    def test_exact_threshold_counts_as_idle(self):
        self.assertIsNotNone(self.run_daemon(idle_ms=300000))

    def test_rejects_bad_arguments(self):
        import subprocess
        r = subprocess.run(["bash", self.DAEMON, "--timeout", "abc", "--game", "/bin/true"],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        r = subprocess.run(["bash", self.DAEMON, "--bogus"], capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)


if __name__ == "__main__":
    unittest.main()
