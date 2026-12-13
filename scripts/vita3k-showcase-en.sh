#!/usr/bin/env bash
set -euo pipefail
openbox > /tmp/showcase-wm.log 2>&1 &
wm=$!
pid=""
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; kill "$wm" 2>/dev/null || true; }
trap cleanup EXIT
launch(){
  "$EMU" --frontend sdl -r VTWI00001 -B OpenGL -F > "capture/emulator-$1.log" 2>&1 &
  pid=$!
  sleep 35
  kill -0 "$pid"
  test -f "$fs/ux0/data/VitaTwitch/log-adlab04.txt"
  grep -q 'startup: TwitchonVita 1.36-adlab04' "$fs/ux0/data/VitaTwitch/log-adlab04.txt"
  xdotool mousemove 959 543
}
snap(){
  kill -0 "$pid"
  import -window root "capture/$1.png"
  identify -format '%wx%h\n' "capture/$1.png"
}
key(){ xdotool keydown "$1"; sleep .16; xdotool keyup "$1"; sleep 1; }
click(){ xdotool mousemove "$1" "$2" mousedown 1; sleep .15; xdotool mouseup 1; sleep 2; xdotool mousemove 959 543; }
launch handheld
snap 01-home
key z
sleep 8
snap 02-categories-candidate
key c
click 860 25
snap 03-account-candidate
key c
key Shift_R
snap 04-settings-candidate
key x
snap 05-playback-settings-candidate
key c
key Down
key Down
key x
snap 06-privacy-settings-candidate
kill "$pid" 2>/dev/null || true
wait "$pid" 2>/dev/null || true
pid=""
cp "$fs/ux0/data/VitaTwitch/log-adlab04.txt" capture/app-handheld.log
printf 'lang=en\nregion=\ntouch=1\ntv_layout=1\npersist_session=0\nprivate=0\nexternal=0\n' > "$fs/ux0/data/VitaTwitch/settings.txt"
launch tv
snap 07-tv-home
key e
sleep 4
snap 08-tv-following-candidate
cp "$fs/ux0/data/VitaTwitch/log-adlab04.txt" capture/app-tv.log
echo 'Captured with X11 import at 960x544, no mock data or account credentials. Candidate screens must be visually reviewed; labels reflect attempted navigation.' >> capture/provenance.txt
