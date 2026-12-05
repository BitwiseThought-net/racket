#!/usr/bin/env bash
# Builds the unit tests with gcov instrumentation, runs them and reports line coverage.
#   scripts/coverage.sh [--threshold 95] [--json ci-out/coverage.json] [--markdown ci-out/coverage.md]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

THRESHOLD=95
JSON=""
MARKDOWN=""
while [ $# -gt 0 ]; do
  case "$1" in
    --threshold) THRESHOLD="$2"; shift 2 ;;
    --json)      JSON="$2"; shift 2 ;;
    --markdown)  MARKDOWN="$2"; shift 2 ;;
    -h|--help)   sed -n '2,3p' "$0"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

BUILD=build/coverage
GEN=()
command -v ninja >/dev/null 2>&1 && GEN=(-G Ninja)

rm -rf "$BUILD"
cmake -S Tests -B "$BUILD" "${GEN[@]}" -DCMAKE_BUILD_TYPE=Debug -DRACKET_COVERAGE=ON
cmake --build "$BUILD"
"$BUILD/bin/racket_tests"

ARGS=(--build-dir "$BUILD" --threshold "$THRESHOLD")
[ -n "$JSON" ] && ARGS+=(--json "$JSON")
[ -n "$MARKDOWN" ] && ARGS+=(--markdown "$MARKDOWN")
python3 scripts/coverage_report.py "${ARGS[@]}"
