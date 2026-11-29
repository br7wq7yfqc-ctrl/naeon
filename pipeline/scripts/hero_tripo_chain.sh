#!/bin/zsh
# Tripo v3 chain for one hero (NAEON heroes v2). Never prints the key (tripo_v3.py reads it from env/.env).
#   hero_tripo_chain.sh gen <hero>   upload front/left/back/right orthos -> multiview v3.1 detailed+PBR -> <hero>_gen.glb (60 cr)
#   hero_tripo_chain.sh rig <hero>   rig-check (free) -> rig mixamo biped (25) -> retarget idle/walk/run in place (30) -> <hero>_anim.glb
# Budget guard: BUDGET_START (balance before the batch) and BUDGET_MAX (max spend) abort before a call that would exceed it.
cd "$(dirname "$0")/../.." || exit 1
T="python3 pipeline/scripts/tripo_v3.py"; H=${2:?hero}; O=pipeline/local/tripo_v3/$H; mkdir -p $O
BUDGET_START=${BUDGET_START:-2715}; BUDGET_MAX=${BUDGET_MAX:-520}
guard() {  # $1 = cost of the next call
  local bal=$($T balance | python3 -c "import json,sys; print(json.load(sys.stdin)['balance'])")
  local spent=$(python3 -c "print($BUDGET_START-$bal)")
  echo "balance $bal spent $spent next $1"
  python3 -c "import sys; sys.exit(0 if $BUDGET_START-$bal+$1 <= $BUDGET_MAX else 1)" || { echo "BUDGET STOP"; exit 3; }
}
case "$1" in
  gen)
    guard 60
    V=assets/heroes/v2/orthos
    typeset -A tok
    for v in front left back right; do tok[$v]=$($T upload $V/${H}_$v.png | awk '{print $NF}'); done
    id=$($T multiview --front $tok[front] --left $tok[left] --back $tok[back] --right $tok[right]) || exit 1
    echo $id > $O/gen_task.txt; echo "gen task $id"
    $T wait $id --out $O/${H}_gen.glb || exit 2 ;;
  rig)
    gid=$(cat $O/gen_task.txt)
    cid=$($T rig-check $gid) && $T wait $cid | tee $O/rigcheck.json | grep -q '"riggable": true' || { echo "NOT RIGGABLE"; exit 4; }
    guard 25
    rid=$($T rig $gid) || exit 1; echo $rid > $O/rig_task.txt; echo "rig task $rid"
    $T wait $rid --out $O/${H}_rig.glb || exit 2
    guard 30
    aid=$($T retarget $rid --anims preset:idle,preset:walk,preset:run --in-place) || exit 1
    echo $aid > $O/anim_task.txt; echo "anim task $aid"
    $T wait $aid --out $O/${H}_anim.glb || exit 2
    $T balance ;;
esac
