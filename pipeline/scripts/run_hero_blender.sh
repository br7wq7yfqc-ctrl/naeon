#!/bin/zsh
# Process the five hero GLBs from pipeline/inbox with Blender headless.
cd /Users/vladmann/Documents/naeon || exit 1
B=/Applications/Blender.app/Contents/MacOS/Blender
OUT=godot/local/heroes; R=assets/heroes/renders
mkdir -p $OUT $R assets/heroes/logs
for pair in egida:1.85 medoed:1.50 felix:1.83 avian:1.90 ursus:2.25; do
  h=${pair%%:*}; m=${pair##*:}
  $B -b --python pipeline/scripts/hero_blender_process.py -- pipeline/inbox/hero_${h}${SRC_SUFFIX-_storm}/model.glb hero_$h $m $OUT $R > assets/heroes/logs/blender_$h.log 2>&1
  grep HERO_INFO assets/heroes/logs/blender_$h.log || echo "FAIL $h"
done
