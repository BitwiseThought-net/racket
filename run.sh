#!/usr/bin/env bash
# Racket: runs the built standalone game (Packaged/Linux/Racket.sh). Does not use the Unreal Editor.
#
#   ./run.sh                    start the game in a window
#   ./run.sh --build            build first if the game has not been built yet
#   ./run.sh --smoke            headless start-up test: launches, initialises, quits (used by CI)
#   ./run.sh --tests            build and run the unit tests only
#   ./run.sh -- -fullscreen     everything after -- goes to the game (replaces the default window size)
set -euo pipefail
# shellcheck source=scripts/common.sh
. "$(dirname "${BASH_SOURCE[0]}")/scripts/common.sh"

BUILD_FIRST=0; SMOKE=0; TESTS=0; GAME_ARGS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --build) BUILD_FIRST=1; shift ;;
    --smoke) SMOKE=1; shift ;;
    --tests) TESTS=1; shift ;;
    -h|--help) sed -n '2,9p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    --) shift; GAME_ARGS=("$@"); break ;;
    *) die "unknown argument: $1 (pass game arguments after --)" ;;
  esac
done

if [ "$TESTS" -eq 1 ]; then
  exec "$ROOT/build.sh" --skip-prereqs --skip-game
fi

if ! GAME="$(find_packaged_game)"; then
  if [ "$BUILD_FIRST" -eq 1 ]; then
    "$ROOT/build.sh"
    GAME="$(find_packaged_game)" || die "Build finished but the game was not found."
  else
    die "Racket has not been built yet. Run ./build.sh first (or ./run.sh --build)."
  fi
fi

if [ "$SMOKE" -eq 1 ]; then
  log "Smoke test: headless start-up and quit"
  rc=0
  timeout 180 "$GAME" -nullrhi -nosound -unattended -stdout -FullStdOutLogOutput "-ExecCmds=quit" || rc=$?
  [ "$rc" -eq 0 ] || die "Smoke test failed (exit code $rc; 124 means it timed out)."
  echo "Smoke test passed."
  exit 0
fi

[ ${#GAME_ARGS[@]} -gt 0 ] || GAME_ARGS=(-windowed -ResX=1400 -ResY=1000)
log "Starting Racket"
exec "$GAME" "${GAME_ARGS[@]}"
