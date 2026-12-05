#!/usr/bin/env python3
"""Generates the README status badges (flat SVGs) from CI results. No dependencies.

    python3 scripts/make_badges.py --out badges \
        --linux-log ci-out/linux/test.log --windows-log ci-out/windows/test.log \
        --coverage-json ci-out/coverage/coverage.json --result success

Writes: ci.svg, tests.svg, tests-linux.svg, tests-windows.svg, coverage.svg
A missing input produces a grey "unknown" badge rather than an error, so a failed job still
updates the badges instead of leaving stale green ones.
"""
import argparse
import json
import os
import re
import sys
from xml.sax.saxutils import escape

GREEN, LIME, OLIVE, YELLOW, ORANGE, RED, GREY = (
    "#4c1", "#97ca00", "#a4a61d", "#dfb317", "#fe7d37", "#e05d44", "#9f9f9f")

RESULT_RE = re.compile(r"RESULT:\s*passed=(\d+)\s+failed=(\d+)\s+total=(\d+)")


def parse_test_log(path):
    """Returns (passed, failed, total), 'error' if the log has no summary, or None if it is missing."""
    if not path or not os.path.isfile(path):
        return None
    with open(path, errors="replace") as fh:
        matches = RESULT_RE.findall(fh.read())
    if not matches:
        return "error"
    passed, failed, total = (int(x) for x in matches[-1])
    return passed, failed, total


def read_coverage(path):
    """Returns total line-coverage percent, or None if unavailable."""
    if not path or not os.path.isfile(path):
        return None
    try:
        with open(path) as fh:
            return float(json.load(fh)["percent"])
    except (ValueError, KeyError, TypeError):
        return None


def coverage_color(percent):
    if percent >= 95:
        return GREEN
    if percent >= 85:
        return LIME
    if percent >= 75:
        return OLIVE
    if percent >= 60:
        return YELLOW
    if percent >= 40:
        return ORANGE
    return RED


def _text_width(text):
    # Per-character estimate. Text is later forced to exactly this width (textLength), so a
    # slightly-off estimate shows as a tiny glyph stretch, never as overflow.
    return int(len(text) * 6.6 + 0.5)


def badge_svg(label, value, color):
    """A shields.io-style flat badge."""
    label_tw, value_tw = _text_width(label), _text_width(value)
    label_w, value_w = label_tw + 14, value_tw + 14  # 7px padding each side
    total = label_w + value_w
    lx = 7
    vx = label_w + 7
    uid = re.sub(r"[^a-z0-9]", "", (label + value).lower())  # unique ids: safe to inline several badges in one page
    label, value = (escape(t, {'"': "&quot;"}) for t in (label, value))
    return (
        '<svg xmlns="http://www.w3.org/2000/svg" width="%(w)d" height="20" role="img" '
        'aria-label="%(l)s: %(v)s">\n'
        '<title>%(l)s: %(v)s</title>\n'
        '<linearGradient id="s%(u)s" x2="0" y2="100%%"><stop offset="0" stop-color="#bbb" stop-opacity=".1"/>'
        '<stop offset="1" stop-opacity=".1"/></linearGradient>\n'
        '<clipPath id="r%(u)s"><rect width="%(w)d" height="20" rx="3" fill="#fff"/></clipPath>\n'
        '<g clip-path="url(#r%(u)s)"><rect width="%(lw)d" height="20" fill="#555"/>'
        '<rect x="%(lw)d" width="%(vw)d" height="20" fill="%(c)s"/>'
        '<rect width="%(w)d" height="20" fill="url(#s%(u)s)"/></g>\n'
        '<g fill="#fff" font-family="Verdana,Geneva,DejaVu Sans,sans-serif" '
        'text-rendering="geometricPrecision" font-size="11">\n'
        '<text x="%(lx)d" y="15" fill="#010101" fill-opacity=".3" textLength="%(ltw)d" lengthAdjust="spacingAndGlyphs">%(l)s</text>'
        '<text x="%(lx)d" y="14" textLength="%(ltw)d" lengthAdjust="spacingAndGlyphs">%(l)s</text>\n'
        '<text x="%(vx)d" y="15" fill="#010101" fill-opacity=".3" textLength="%(vtw)d" lengthAdjust="spacingAndGlyphs">%(v)s</text>'
        '<text x="%(vx)d" y="14" textLength="%(vtw)d" lengthAdjust="spacingAndGlyphs">%(v)s</text>\n'
        '</g></svg>\n'
    ) % {"w": total, "lw": label_w, "vw": value_w, "c": color, "l": label, "v": value, "lx": lx, "vx": vx,
        "ltw": label_tw, "vtw": value_tw, "u": uid}


def tests_badge(label, parsed):
    if parsed is None:
        return badge_svg(label, "unknown", GREY)
    if parsed == "error":
        return badge_svg(label, "error", RED)
    passed, failed, total = parsed
    if failed > 0:
        return badge_svg(label, "%d failed" % failed, RED)
    if total == 0:
        return badge_svg(label, "no tests", GREY)
    return badge_svg(label, "%d passed" % passed, GREEN)


def combine(results):
    """Sums per-OS results. Any 'error' wins; missing logs are skipped; nothing at all -> None."""
    present = [r for r in results if r is not None]
    if not present:
        return None
    if any(r == "error" for r in present):
        return "error"
    return tuple(sum(r[i] for r in present) for i in range(3))


def overall_badge(result):
    table = {
        "success": ("passing", GREEN),
        "failure": ("failing", RED),
        "cancelled": ("cancelled", GREY),
    }
    value, color = table.get(result, ("unknown", GREY))
    return badge_svg("build", value, color)


def coverage_badge(percent):
    if percent is None:
        return badge_svg("coverage", "unknown", GREY)
    return badge_svg("coverage", "%.1f%%" % percent, coverage_color(percent))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="badges", help="output directory (default: badges)")
    ap.add_argument("--linux-log", help="test output from the Linux job")
    ap.add_argument("--windows-log", help="test output from the Windows job")
    ap.add_argument("--coverage-json", help="JSON written by coverage_report.py")
    ap.add_argument("--result", default="unknown", choices=["success", "failure", "cancelled", "unknown"],
                    help="overall workflow result")
    args = ap.parse_args(argv)

    linux = parse_test_log(args.linux_log)
    windows = parse_test_log(args.windows_log)
    percent = read_coverage(args.coverage_json)

    os.makedirs(args.out, exist_ok=True)
    outputs = {
        "ci.svg": overall_badge(args.result),
        "tests.svg": tests_badge("tests", combine([linux, windows])),
        "tests-linux.svg": tests_badge("tests (linux)", linux),
        "tests-windows.svg": tests_badge("tests (windows)", windows),
        "coverage.svg": coverage_badge(percent),
    }
    for name, svg in outputs.items():
        with open(os.path.join(args.out, name), "w") as fh:
            fh.write(svg)
        print("wrote", os.path.join(args.out, name))
    return 0


if __name__ == "__main__":
    sys.exit(main())
