#!/usr/bin/env bash
# Racket: build script for Ubuntu / Debian-family Linux.
#
#   ./build.sh                     install prerequisites, run the unit tests, package the standalone game
#   ./build.sh --skip-prereqs      skip the apt-get step
#   ./build.sh --skip-tests        skip the unit tests
#   ./build.sh --skip-game         only prerequisites + unit tests (no Unreal Engine needed)
#   ./build.sh --ue-archive FILE   unpack an Unreal Engine Linux download (zip/tar.gz) to ~/UnrealEngine first
#   ./build.sh --config Shipping   package a Shipping build instead of Development
#
# Output: Packaged/Linux/Racket.sh   (run it with ./run.sh)
#
# Unreal Engine itself cannot be installed by a script: Epic only distributes it behind an Epic
# account login. Download the Linux build from https://www.unrealengine.com, then either set
# UE_ROOT to the folder containing Engine/, or pass the downloaded archive with --ue-archive.
set -euo pipefail
# shellcheck source=scripts/common.sh
. "$(dirname "${BASH_SOURCE[0]}")/scripts/common.sh"

SKIP_PREREQS=0; SKIP_TESTS=0; SKIP_GAME=0; UE_ARCHIVE=""; CONFIG="Development"

usage() { sed -n '2,15p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

while [ $# -gt 0 ]; do
  case "$1" in
    --skip-prereqs) SKIP_PREREQS=1; shift ;;
    --skip-tests)   SKIP_TESTS=1; shift ;;
    --skip-game)    SKIP_GAME=1; shift ;;
    --ue-archive)   [ $# -ge 2 ] || die "--ue-archive needs a file"; UE_ARCHIVE="$2"; shift 2 ;;
    --config)       [ $# -ge 2 ] || die "--config needs a value"; CONFIG="$2"; shift 2 ;;
    -h|--help)      usage; exit 0 ;;
    *) usage >&2; die "unknown argument: $1" ;;
  esac
done
case "$CONFIG" in Development|Shipping) ;; *) die "--config must be Development or Shipping" ;; esac

install_prereqs() {
  log "Installing prerequisites"
  if ! command -v apt-get >/dev/null 2>&1; then
    warn "apt-get not found. Install by hand: a C++17 compiler, cmake, ninja, git, curl, zip/unzip, python3, ALSA/PulseAudio development headers. Then re-run with --skip-prereqs."
    return 0
  fi
  local sudo=""
  if [ "$(id -u)" -ne 0 ]; then
    command -v sudo >/dev/null 2>&1 || die "Installing packages needs root and sudo is not available. Re-run as root, or install the prerequisites yourself and use --skip-prereqs."
    sudo="sudo"
  fi
  local pkgs=(build-essential cmake ninja-build git curl zip unzip python3 pkg-config
              libasound2-dev libpulse-dev libgl1 libvulkan1 libxkbcommon0 libxcursor1 libxi6
              libxrandr2 libxinerama1 libnss3)
  local missing=() p
  for p in "${pkgs[@]}"; do
    dpkg -s "$p" >/dev/null 2>&1 || missing+=("$p")
  done
  if [ ${#missing[@]} -eq 0 ]; then
    echo "All prerequisites are already installed."
    return 0
  fi
  echo "Installing: ${missing[*]}"
  $sudo apt-get update
  DEBIAN_FRONTEND=noninteractive $sudo apt-get install -y "${missing[@]}"
}

run_unit_tests() {
  log "Building and running the unit tests"
  local gen=()
  command -v ninja >/dev/null 2>&1 && gen=(-G Ninja)
  cmake -S "$ROOT/Tests" -B "$ROOT/build/tests" "${gen[@]}" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$ROOT/build/tests"
  "$ROOT/build/tests/bin/racket_tests"
}

install_ue_from_archive() {
  local archive="$1" dest="${UE_INSTALL_DIR:-$HOME/UnrealEngine}" tmp runuat root

  # Never delete anything: refuse unless the destination is absent or an empty folder. (An earlier
  # version ran `rm -rf "$dest"`, which could wipe an existing install or a mis-set UE_INSTALL_DIR.)
  case "$dest" in
    ""|"/"|"$HOME"|"$HOME/") die "Refusing to install Unreal Engine into '$dest'. Set UE_INSTALL_DIR to a dedicated folder." ;;
  esac
  if [ -e "$dest" ] && { [ ! -d "$dest" ] || [ -n "$(ls -A "$dest" 2>/dev/null)" ]; }; then
    if is_ue_root "$dest"; then
      die "An Unreal Engine install already exists at $dest. Use it: export UE_ROOT=\"$dest\" (or remove it first to reinstall)."
    fi
    die "$dest already exists and is not empty. Move it away, or set UE_INSTALL_DIR to another folder."
  fi

  [ -f "$archive" ] || die "Engine archive not found: $archive"
  log "Unpacking Unreal Engine into $dest (this takes a while)"
  tmp="$(mktemp -d "$HOME/.ue-extract.XXXXXX")"
  # Extract with the tools' default path-traversal protections (they drop leading '/' and refuse '..').
  case "$archive" in
    *.zip)          unzip -q "$archive" -d "$tmp" ;;
    *.tar.gz|*.tgz) tar -xzf "$archive" -C "$tmp" ;;
    *) rm -rf "$tmp"; die "Unsupported archive type (expected .zip, .tar.gz or .tgz): $archive" ;;
  esac
  runuat="$(find "$tmp" -maxdepth 6 -path '*Engine/Build/BatchFiles/RunUAT.sh' -print -quit)"
  if [ -z "$runuat" ]; then
    rm -rf "$tmp"
    die "That archive does not look like an Unreal Engine install (no Engine/Build/BatchFiles/RunUAT.sh)."
  fi
  root="${runuat%/Engine/Build/BatchFiles/RunUAT.sh}"
  [ ! -d "$dest" ] || rmdir "$dest"   # only ever removes an EMPTY folder
  mkdir -p "$(dirname "$dest")"
  mv "$root" "$dest"
  rm -rf "$tmp"
  find "$dest/Engine" -name '*.sh' -exec chmod +x {} + 2>/dev/null || true
  find "$dest/Engine/Binaries/Linux" -maxdepth 1 -type f -exec chmod +x {} + 2>/dev/null || true
  export UE_ROOT="$dest"
  echo "Engine installed at $dest"
}

print_engine_help() {
  cat >&2 <<'MSG'

Unreal Engine was not found, so the standalone game could not be packaged.
The engine is the only thing missing.

Unreal Engine is distributed by Epic behind an Epic account login, so this script cannot download it.
Do ONE of the following, then re-run ./build.sh:

  1. Download "Linux Unreal Engine 5.x" from https://www.unrealengine.com/linux (5.3 or newer),
     then:  ./build.sh --ue-archive ~/Downloads/Linux_Unreal_Engine_5.x.y.zip
  2. Already have it?  export UE_ROOT=/path/to/UnrealEngine   (the folder that contains Engine/)

MSG
}

build_game() {
  local ue ver major minor game
  if ! ue="$(find_ue_root)"; then
    print_engine_help
    return 2
  fi
  if ver="$(ue_version "$ue")"; then
    major="${ver%%.*}"; minor="${ver##*.}"
    if [ "$major" -lt 5 ] || { [ "$major" -eq 5 ] && [ "$minor" -lt 3 ]; }; then
      die "Unreal Engine $ver found at $ue, but Racket needs 5.3 or newer (microphone capture API)."
    fi
  else
    ver="unknown version"
  fi

  log "Packaging the standalone game with Unreal Engine $ver ($ue), configuration: $CONFIG"
  "$ue/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
    -project="$UPROJECT" -noP4 -utf8output \
    -platform=Linux -clientconfig="$CONFIG" \
    -build -cook -stage -pak -archive -archivedirectory="$PACKAGED_DIR"

  game="$(find_packaged_game)" || die "Packaging finished but no $PROJECT_NAME.sh was found under $PACKAGED_DIR."
  # Ship the settings file next to the game (never overwrite one the user has already edited).
  [ -f "$(dirname "$game")/config.json" ] || cp "$ROOT/config.json" "$(dirname "$game")/config.json"
  log "Built: $game"
  log "Settings file: $(dirname "$game")/config.json  (edit THIS copy; a rebuild never overwrites it, and the template in the project root is not read by the game)"
  echo "Run it with: ./run.sh"
}

[ "$SKIP_PREREQS" -eq 1 ] || install_prereqs
[ "$SKIP_TESTS" -eq 1 ]   || run_unit_tests
[ -z "$UE_ARCHIVE" ]      || install_ue_from_archive "$UE_ARCHIVE"

if [ "$SKIP_GAME" -eq 1 ]; then
  log "Done (game packaging skipped)."
  exit 0
fi
build_game
