# Shared helpers for build.sh and run.sh (Linux). Sourced, not executed.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT_NAME="Racket"
UPROJECT="$ROOT/$PROJECT_NAME.uproject"
PACKAGED_DIR="$ROOT/Packaged"

log()  { printf '\n\033[1;34m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33mwarning:\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

is_ue_root() { [ -n "${1:-}" ] && [ -x "$1/Engine/Build/BatchFiles/RunUAT.sh" ]; }

# Prints the Unreal Engine root (the folder containing Engine/). Honours $UE_ROOT first, then looks
# in the usual places. Returns 1 if none is found.
find_ue_root() {
  if [ -n "${UE_ROOT:-}" ] && ! is_ue_root "$UE_ROOT"; then
    warn "UE_ROOT='$UE_ROOT' does not contain Engine/Build/BatchFiles/RunUAT.sh; searching elsewhere."
  fi
  local candidate
  shopt -s nullglob
  for candidate in "${UE_ROOT:-}" "$HOME/UnrealEngine" "$HOME"/UnrealEngine-* "$HOME"/UE_5.* \
                   "$HOME"/Epic/UE_5.* /opt/UnrealEngine /opt/UE_5.* /opt/unreal-engine*; do
    if is_ue_root "$candidate"; then
      shopt -u nullglob
      printf '%s\n' "$candidate"
      return 0
    fi
  done
  shopt -u nullglob
  return 1
}

# Prints "<major>.<minor>" of an engine install.
ue_version() {
  local f="$1/Engine/Build/Build.version" major minor
  [ -f "$f" ] || return 1
  major="$(sed -n 's/.*"MajorVersion"[^0-9]*\([0-9][0-9]*\).*/\1/p' "$f" | head -n1)"
  minor="$(sed -n 's/.*"MinorVersion"[^0-9]*\([0-9][0-9]*\).*/\1/p' "$f" | head -n1)"
  [ -n "$major" ] && [ -n "$minor" ] || return 1
  printf '%s.%s\n' "$major" "$minor"
}

# Prints the path of the packaged game launcher, or returns 1 if the game has not been built.
find_packaged_game() {
  local f="$PACKAGED_DIR/Linux/$PROJECT_NAME.sh"
  if [ -x "$f" ]; then printf '%s\n' "$f"; return 0; fi
  f="$(find "$PACKAGED_DIR" -maxdepth 3 -name "$PROJECT_NAME.sh" -type f 2>/dev/null | head -n1)"
  if [ -n "$f" ]; then printf '%s\n' "$f"; return 0; fi
  return 1
}
