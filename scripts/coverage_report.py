#!/usr/bin/env python3
"""Line-coverage report from gcov, with no third-party dependencies.

Runs `gcov --json-format --stdout` over every .gcda file in a build directory, merges the
results, keeps only files under --include (default: Source/Racket), prints a per-file table,
optionally writes JSON, and exits non-zero if total line coverage is below --threshold.

    python3 scripts/coverage_report.py --build-dir build/cov --threshold 95 --json ci-out/coverage.json
"""
import argparse
import json
import os
import subprocess
import sys


def run_gcov(gcda, gcov_tool):
    """Returns the list of JSON documents gcov prints for one .gcda file."""
    proc = subprocess.run(
        [gcov_tool, "--json-format", "--stdout", gcda],
        cwd=os.path.dirname(gcda) or ".",
        capture_output=True,
        text=True,
    )
    if proc.returncode != 0:
        raise RuntimeError("gcov failed for %s:\n%s" % (gcda, proc.stderr))
    docs = []
    for line in proc.stdout.splitlines():
        line = line.strip()
        if line.startswith("{"):
            docs.append(json.loads(line))
    return docs


def collect(build_dir, source_root, include, gcov_tool="gcov"):
    """Returns {relative_path: {line_number: hit_bool}} for files under `include`."""
    include_abs = os.path.realpath(os.path.join(source_root, include))
    merged = {}
    for dirpath, _dirs, files in os.walk(os.path.abspath(build_dir)):
        for name in files:
            if not name.endswith(".gcda"):
                continue
            gcda = os.path.join(dirpath, name)
            for doc in run_gcov(gcda, gcov_tool):
                cwd = doc.get("current_working_directory", dirpath)
                for f in doc.get("files", []):
                    path = os.path.realpath(os.path.join(cwd, f["file"]))
                    if not (path == include_abs or path.startswith(include_abs + os.sep)):
                        continue
                    rel = os.path.relpath(path, os.path.realpath(source_root)).replace(os.sep, "/")
                    lines = merged.setdefault(rel, {})
                    for ln in f.get("lines", []):
                        n = ln["line_number"]
                        lines[n] = lines.get(n, False) or ln.get("count", 0) > 0
    return merged


def summarize(merged):
    files = {}
    total = hit = 0
    for rel in sorted(merged):
        lines = merged[rel]
        f_total = len(lines)
        f_hit = sum(1 for v in lines.values() if v)
        missed = sorted(n for n, v in lines.items() if not v)
        files[rel] = {
            "lines": f_total,
            "covered": f_hit,
            "percent": round(100.0 * f_hit / f_total, 2) if f_total else 100.0,
            "missed_lines": missed,
        }
        total += f_total
        hit += f_hit
    percent = round(100.0 * hit / total, 2) if total else 0.0
    return {"percent": percent, "lines": total, "covered": hit, "files": files}


def format_table(summary):
    out = ["%-38s %7s %8s %8s" % ("File", "Lines", "Covered", "Percent")]
    for rel, f in summary["files"].items():
        out.append("%-38s %7d %8d %7.1f%%" % (rel, f["lines"], f["covered"], f["percent"]))
    out.append("-" * 64)
    out.append("%-38s %7d %8d %7.1f%%" % ("TOTAL", summary["lines"], summary["covered"], summary["percent"]))
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build-dir", required=True, help="CMake build directory containing .gcda files")
    ap.add_argument("--source-root", default=".", help="repository root (default: .)")
    ap.add_argument("--include", default="Source/Racket", help="only report files under this path")
    ap.add_argument("--threshold", type=float, default=0.0, help="fail if total line coverage is below this %%")
    ap.add_argument("--json", help="write the summary to this JSON file")
    ap.add_argument("--markdown", help="write a markdown table (for the CI job summary) to this file")
    ap.add_argument("--gcov", default=os.environ.get("GCOV", "gcov"), help="gcov executable")
    args = ap.parse_args(argv)

    merged = collect(args.build_dir, args.source_root, args.include, args.gcov)
    if not merged:
        print("error: no coverage data found under %s for %s" % (args.build_dir, args.include), file=sys.stderr)
        return 2

    summary = summarize(merged)
    summary["threshold"] = args.threshold
    summary["passed"] = summary["percent"] >= args.threshold
    print(format_table(summary))
    for rel, f in summary["files"].items():
        if f["missed_lines"]:
            print("  uncovered in %s: %s" % (rel, ", ".join(map(str, f["missed_lines"]))))

    if args.json:
        os.makedirs(os.path.dirname(os.path.abspath(args.json)), exist_ok=True)
        with open(args.json, "w") as fh:
            json.dump(summary, fh, indent=2)
    if args.markdown:
        os.makedirs(os.path.dirname(os.path.abspath(args.markdown)), exist_ok=True)
        with open(args.markdown, "w") as fh:
            fh.write("### Line coverage: %.1f%% (threshold %.0f%%)\n\n" % (summary["percent"], args.threshold))
            fh.write("| File | Lines | Covered | % |\n|---|---:|---:|---:|\n")
            for rel, f in summary["files"].items():
                fh.write("| `%s` | %d | %d | %.1f%% |\n" % (rel, f["lines"], f["covered"], f["percent"]))

    if not summary["passed"]:
        print("\nFAIL: coverage %.1f%% is below the %.1f%% threshold" % (summary["percent"], args.threshold),
              file=sys.stderr)
        return 1
    print("\nOK: coverage %.1f%% >= %.1f%%" % (summary["percent"], args.threshold))
    return 0


if __name__ == "__main__":
    sys.exit(main())
