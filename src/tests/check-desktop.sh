#!/usr/bin/env bash
# Run only inside the CI virtual display with the synthetic provider.
set -euo pipefail
test "${EMITE_TEST_MODE:-}" = 1
mkdir -p desktop-check
export XDG_CONFIG_HOME="$(mktemp -d)"
settings="$XDG_CONFIG_HOME/emite/aula.ini"
packaging/arch/src/build/src/emite > desktop-check/ui.log 2>&1 &
app=$!
trap 'kill "$app" 2>/dev/null || true' EXIT
window=$(timeout 15s xdotool search --sync --onlyvisible --name '^Emite$' | head -1)
snapshot() {
  sleep 1
  kill -0 "$app"
  magick import -window "$window" "desktop-check/$1.png"
}
xdotool windowsize "$window" 920 630
snapshot setup
xdotool mousemove --window "$window" 128 28 click 1
snapshot light
grep -q 'Appearance: light' desktop-check/ui.log
grep -qx 'dark=false' "$settings"
xdotool mousemove --window "$window" 163 28 click 1
snapshot dark
grep -q 'Appearance: dark' desktop-check/ui.log
grep -qx 'dark=true' "$settings"
xdotool windowsize "$window" 460 700
snapshot compact
xdotool mousemove --window "$window" 235 648 click 1
snapshot review
grep -q 'Reviewed source before capture' desktop-check/ui.log
if grep -q 'Confirmed source for capture' desktop-check/ui.log; then exit 1; fi
xdotool windowsize "$window" 920 630
sleep 1
xdotool mousemove --window "$window" 730 235 click 1
snapshot screen
xdotool mousemove --window "$window" 760 590 click 1
sleep 1
snapshot live
grep -q 'Confirmed source for capture: screen' desktop-check/ui.log
xdotool windowfocus "$window" key ctrl+shift+p
snapshot privacy
grep -q 'Privacy activated' desktop-check/ui.log
xdotool windowsize "$window" 460 700
snapshot narrow-privacy
xdotool windowsize "$window" 920 630
sleep 1
xdotool mousemove --window "$window" 128 28 click 1
snapshot light-privacy
grep -qx 'dark=false' "$settings"
if grep -E 'CRITICAL|Theme parser error|assertion .*failed|Failed to load icon|Icon .* not present' desktop-check/ui.log; then
  exit 1
fi
