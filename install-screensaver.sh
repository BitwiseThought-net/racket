#!/usr/bin/env bash
# Racket: sets Racket up as a screensaver on Linux (GNOME, KDE, XFCE... any desktop that runs autostart entries).
#
#   ./install-screensaver.sh                   start after 5 idle minutes, and at every login
#   ./install-screensaver.sh --minutes 10      choose the idle time
#   ./install-screensaver.sh --test            run the screensaver right now, as the daemon would
#   ./install-screensaver.sh --uninstall       stop it and remove the autostart entry
#
# Tip: make your desktop's own screen blanking/lock delay LONGER than this, or it will blank the screen first.
set -euo pipefail
# shellcheck source=scripts/common.sh
. "$(dirname "${BASH_SOURCE[0]}")/scripts/common.sh"

MINUTES=5; ACTION=install
while [ $# -gt 0 ]; do
  case "$1" in
    --minutes)   MINUTES="${2:?--minutes needs a value}"; shift 2 ;;
    --uninstall) ACTION=uninstall; shift ;;
    --test)      ACTION=test; shift ;;
    -h|--help)   sed -n '2,10p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) die "unknown argument: $1" ;;
  esac
done
case "$MINUTES" in *[!0-9]*|"") die "--minutes must be a whole number" ;; esac
[ "$MINUTES" -ge 1 ] || die "--minutes must be at least 1"

DAEMON="$ROOT/screensaver/linux/racket-screensaver.sh"
AUTOSTART="${XDG_CONFIG_HOME:-$HOME/.config}/autostart/racket-screensaver.desktop"

stop_daemon() { pkill -f "screensaver/linux/racket-screensaver.sh" 2>/dev/null || true; }

if [ "$ACTION" = uninstall ]; then
  stop_daemon
  rm -f "$AUTOSTART"
  echo "Racket screensaver removed."
  exit 0
fi

GAME="$(find_packaged_game)" || die "Racket has not been built yet. Run ./build.sh first."

if [ "$ACTION" = test ]; then
  log "Starting the screensaver (move the mouse or press a key to exit)"
  exec "$GAME" -screensaver -fullscreen -nosplash
fi

# Idle-time source: GNOME's Mutter works out of the box; otherwise xprintidle (X11) is installed.
if ! gdbus call --session --dest org.gnome.Mutter.IdleMonitor --object-path /org/gnome/Mutter/IdleMonitor/Core \
     --method org.gnome.Mutter.IdleMonitor.GetIdletime >/dev/null 2>&1 && ! command -v xprintidle >/dev/null 2>&1; then
  sudo_cmd=""
  if [ "$(id -u)" -ne 0 ]; then
    command -v sudo >/dev/null 2>&1 || die "Installing xprintidle needs root and sudo is not available. Re-run as root."
    sudo_cmd="sudo"
  fi
  log "Installing xprintidle (reads the idle time on X11 desktops)"
  $sudo_cmd apt-get update
  DEBIAN_FRONTEND=noninteractive $sudo_cmd apt-get install -y xprintidle
fi

mkdir -p "$(dirname "$AUTOSTART")"
cat > "$AUTOSTART" <<EOF
[Desktop Entry]
Type=Application
Name=Racket screensaver
Comment=Starts Racket fullscreen after ${MINUTES} idle minute(s)
Exec=/bin/bash "$DAEMON" --timeout $((MINUTES * 60))
X-GNOME-Autostart-enabled=true
NoDisplay=true
Terminal=false
EOF

stop_daemon
nohup /bin/bash "$DAEMON" --timeout $((MINUTES * 60)) >/dev/null 2>&1 &
disown || true

echo "Racket is now your screensaver; it starts after $MINUTES idle minute(s) and at every login."
echo "  Test now:  ./install-screensaver.sh --test"
echo "  Settings:  run ./run.sh: Up/Down sensitivity and M (mute mic) are saved and used by the screensaver"
echo "  Remove:    ./install-screensaver.sh --uninstall"
echo "  Note: set your desktop's screen-blank/lock delay longer than $MINUTES minute(s)."
