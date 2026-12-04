#!/usr/bin/env bash
# Opens the canvas demo in a nested Hyprland window. Close that window to stop it.
root=$(cd "$(dirname "$0")/.." && pwd)
exec systemd-run --user --collect --unit=hypr-canvas-demo -p MemoryHigh=1000M -p MemoryMax=1400M \
  -E CANVAS_ROOT="$root" -E HYPRLAND_NO_SD_VARS=1 -E HYPRLAND_NO_SD_NOTIFY=1 -E WAYLAND_DISPLAY="$WAYLAND_DISPLAY" \
  Hyprland -c "$root/demo/demo.lua"
