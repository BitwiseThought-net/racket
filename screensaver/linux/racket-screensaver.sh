#!/usr/bin/env bash
# Racket screensaver daemon (Linux).
#
# Linux has no single screensaver API (GNOME's own screensaver only blanks/locks the screen), so this small
# background script plays the part: when you have been idle for --timeout seconds it starts Racket fullscreen in
# screensaver mode, and any key, click or mouse movement ends it. install-screensaver.sh sets it up to start at login.
#
#   racket-screensaver.sh [--timeout SECONDS] [--game PATH] [--poll SECONDS] [--max-loops N]
#
# Idle time comes from GNOME's Mutter (works on Wayland and X11) or, failing that, xprintidle (X11).
# (For tests only: when RACKET_TEST_MODE=1, RACKET_IDLE_CMD, a shell command that prints the idle time in
# milliseconds, overrides both. It is ignored otherwise, so a stray environment variable cannot run commands.)
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=../../scripts/common.sh
. "$HERE/../../scripts/common.sh"

TIMEOUT=300
POLL=10
MAX_LOOPS=0
GAME=""
while [ $# -gt 0 ]; do
  case "$1" in
    --timeout)   TIMEOUT="${2:?--timeout needs a value}"; shift 2 ;;
    --poll)      POLL="${2:?--poll needs a value}"; shift 2 ;;
    --game)      GAME="${2:?--game needs a value}"; shift 2 ;;
    --max-loops) MAX_LOOPS="${2:?--max-loops needs a value}"; shift 2 ;;
    -h|--help)   sed -n '2,11p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) die "unknown argument: $1" ;;
  esac
done
case "$TIMEOUT$POLL$MAX_LOOPS" in *[!0-9]*|"") die "--timeout, --poll and --max-loops must be whole numbers" ;; esac
[ "$TIMEOUT" -ge 1 ] || die "--timeout must be at least 1 second"
[ "$POLL" -ge 1 ] || POLL=1

if [ -z "$GAME" ]; then
  GAME="$(find_packaged_game)" || die "Racket has not been built yet. Run ./build.sh first."
fi
[ -x "$GAME" ] || die "game not found or not executable: $GAME"

# Prints the idle time in milliseconds; returns 1 if it cannot be determined.
idle_ms() {
  local out
  if [ "${RACKET_TEST_MODE:-}" = 1 ] && [ -n "${RACKET_IDLE_CMD:-}" ]; then
    out="$(bash -c "$RACKET_IDLE_CMD" 2>/dev/null)" || return 1
  elif out="$(gdbus call --session --dest org.gnome.Mutter.IdleMonitor \
        --object-path /org/gnome/Mutter/IdleMonitor/Core \
        --method org.gnome.Mutter.IdleMonitor.GetIdletime 2>/dev/null)"; then
    :
  elif command -v xprintidle >/dev/null 2>&1; then
    out="$(xprintidle 2>/dev/null)" || return 1
  else
    return 1
  fi
  out="$(printf '%s' "$out" | grep -o '[0-9]\+' | head -n1)"
  [ -n "$out" ] || return 1
  printf '%s\n' "$out"
}

# True if the session is locked (do not draw over the lock screen).
session_locked() {
  [ -n "${XDG_SESSION_ID:-}" ] || return 1
  [ "$(loginctl show-session "$XDG_SESSION_ID" -p LockedHint --value 2>/dev/null)" = "yes" ]
}

# Resolution of the current display, e.g. 1920x1080 (empty if unknown).
display_size() {
  command -v xrandr >/dev/null 2>&1 || return 0
  xrandr --current 2>/dev/null | awk '/\*/ { print $1; exit }'
}

run_saver() {
  local size args
  args=(-screensaver -fullscreen -nosplash)
  size="$(display_size)"
  if [[ "$size" =~ ^([0-9]+)x([0-9]+)$ ]]; then
    args+=("-ResX=${BASH_REMATCH[1]}" "-ResY=${BASH_REMATCH[2]}")
  fi
  "$GAME" "${args[@]}" >/dev/null 2>&1
}

loops=0
while :; do
  if [ "$MAX_LOOPS" -gt 0 ] && [ "$loops" -ge "$MAX_LOOPS" ]; then exit 0; fi
  loops=$((loops + 1))

  idle="$(idle_ms)" || idle=""
  if [ -n "$idle" ] && [ "$idle" -ge $((TIMEOUT * 1000)) ] && ! session_locked; then
    started=$SECONDS
    run_saver
    # If it ended almost immediately it probably failed to start: back off instead of retrying every poll.
    if [ $((SECONDS - started)) -lt 3 ]; then sleep 60; fi
  fi
  sleep "$POLL"
done
