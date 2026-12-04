#!/usr/bin/env bash
# Runs inside the nested session: load the plugin, turn on gestures, open three windows spread past the screen.
hyprctl plugin load "$CANVAS_ROOT/plugin/hypr-canvas.so"
hyprctl dispatch "function() hl.plugin.canvas.gestures(true) end"
i=0
for pos in "80 80" "900 260" "200 800"; do
  i=$((i + 1)); kitty --class "demo$i" &
  for _ in $(seq 40); do
    a=$(hyprctl clients -j | python3 -c "import json,sys;print(next((c['address'] for c in json.load(sys.stdin) if c['class']=='demo$i'),''))"); [ -n "$a" ] && break; sleep 0.2
  done
  read -r x y <<<"$pos"
  hyprctl dispatch "hl.dsp.window.resize({ window = \"address:$a\", x = 700, y = 450, exact = true })"
  hyprctl dispatch "hl.dsp.window.move({ window = \"address:$a\", x = $x, y = $y, relative = false })"
done
wait
