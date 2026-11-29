#!/bin/zsh
# NAEON hero viewer helper (macOS). Usage:
#   scripts/hero_viewer.sh import        # headless import of the godot project
#   scripts/hero_viewer.sh check         # headless load of the viewer scene (prints errors, quits)
#   scripts/hero_viewer.sh shots <dir>   # windowed run, saves viewer_*.png into <dir>, quits
#   scripts/hero_viewer.sh run           # interactive viewer
cd "$(dirname "$0")/.." || exit 1
GODOT=${GODOT:-/Applications/Godot.app/Contents/MacOS/Godot}
SCENE=res://scenes/tools/hero_viewer.tscn
case "$1" in
  import) "$GODOT" --headless --path godot --import ;;
  check)  "$GODOT" --headless --path godot --quit-after 30 "$SCENE" ;;
  shots)  "$GODOT" --path godot --resolution 1600x900 "$SCENE" -- --shots="${2:?dir}" ;;
  run|*)  "$GODOT" --path godot "$SCENE" ;;
esac
