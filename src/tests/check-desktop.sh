#!/usr/bin/env bash
# Run only inside the CI virtual display with the synthetic provider.
set -euo pipefail
test "${EMITE_TEST_MODE:-}" = 1
mkdir -p desktop-check
packaging/arch/src/build/src/emite > desktop-check/ui.log 2>&1 &
app=$!
trap 'kill "$app" 2>/dev/null || true' EXIT
window=$(timeout 15s xdotool search --sync --onlyvisible --name '^Emite$' | head -1)
snapshot() {
  sleep 1
  kill -0 "$app"
  magick import -window "$window" "desktop-check/$1.png"
}
snapshot setup
xdotool windowsize "$window" 460 700
snapshot compact
xdotool windowsize "$window" 920 630
sleep 1
xdotool mousemove --window "$window" 730 210 click 1
snapshot screen
if grep -E 'CRITICAL|Theme parser error|assertion .*failed' desktop-check/ui.log; then
  exit 1
fi
